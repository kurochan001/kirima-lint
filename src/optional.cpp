// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

const Statement &sequenceBody(const Statement &s) {
    if (auto block = s.as_if<BlockStatement>();
        block && block->blockKind == StatementBlockKind::Sequential)
        return sequenceBody(block->body);
    if (auto list = s.as_if<StatementList>(); list && list->list.size() == 1)
        return sequenceBody(*list->list.front());
    return s;
}

AdviceList inspectDrivers(const VariableSymbol &var, const Expression *init, const Context &ctx,
                          const analysis::AnalysisManager &manager) {
    const auto &report = ctx.report;
    if (!init)
        return {};
    Advice item{"KL-RTL-004",
                var.location,
                report.local("A process also drives this initialized variable. Check power-up "
                             "and reset behavior against your synthesis policy.",
                             "宣言時に初期化した変数をプロセスでも駆動しています。"
                             "電源投入時とリセット時の動作を合成方針に照らして確認してください。"),
                {{"variable", var.name}, {"drivers", Json::array()}},
                {}};
    for (auto driver : manager.getDrivers(var)) {
        if (driver->flags.has(analysis::DriverFlags::Initializer))
            continue;
        auto site = driver->getSourceRange().start();
        if (ctx.find("mixed-var-assigns", site) || ctx.find("multiple-always-assigns", site))
            return {};
        auto proc = driver->containingSymbol->as_if<ProceduralBlockSymbol>();
        if (!proc || (proc->procedureKind != ProceduralBlockKind::AlwaysFF &&
                      proc->procedureKind != ProceduralBlockKind::AlwaysComb &&
                      proc->procedureKind != ProceduralBlockKind::AlwaysLatch))
            continue;
        auto kind = toString(proc->procedureKind);
        item.evidence["drivers"].push_back(kind);
        item.related.emplace_back(site, std::string(kind));
    }
    if (item.related.empty())
        return {};
    item.related.emplace_back(init->sourceRange.start(),
                              report.local("declaration initializer", "宣言時の初期化"));
    return {std::move(item)};
}

namespace {
const Statement &unwrapBlock(const Statement &s) {
    if (auto block = s.as_if<BlockStatement>();
        block && block->blockKind == StatementBlockKind::Sequential)
        return unwrapBlock(block->body);
    if (auto list = s.as_if<StatementList>(); list && list->list.size() == 1)
        return unwrapBlock(*list->list.front());
    return s;
}

const AssignmentExpression *assignment(const Statement &s) {
    auto stmt = unwrapBlock(s).as_if<ExpressionStatement>();
    auto assign = stmt ? stmt->expr.as_if<AssignmentExpression>() : nullptr;
    if (!assign || assign->isNonBlocking() || assign->timingControl || assign->isCompound() ||
        assign->left().kind != ExpressionKind::NamedValue || !assign->left().getSymbolReference())
        return nullptr;
    return assign;
}

void readBeforeWrite(AdviceList &result, const Statement &s, const Report &report) {
    // Stop at the first control-flow boundary. Only an unconditional prefix
    // of whole-variable assignments has a known write order here.
    std::set<const Symbol *> assigned;
    auto scan = [&](const Statement &stmt) {
        auto assign = assignment(stmt);
        if (!assign)
            return false;
        auto target = assign->left().getSymbolReference();
        if (!assigned.insert(target).second)
            return true;
        SourceLocation read;
        assign->right().visitSymbolReferences([&](const Expression &expr, const Symbol &sym) {
            if (!read && target == &sym)
                read = expr.sourceRange.start();
        });
        if (read) {
            result.push_back(
                {"KL-RTL-005",
                 read,
                 report.local("This always_comb assignment reads its target before writing it. "
                              "Check the intended default and feedback.",
                              "always_comb で代入先の値を代入前に読んでいます。"
                              "既定値とフィードバックの意図を確認してください。"),
                 {{"variable", target->name}, {"process", "always_comb"}},
                 {{assign->left().sourceRange.start(), report.local("assignment target", "代入先")},
                  {target->location, report.local("declaration", "宣言")}}});
        }
        return true;
    };
    if (auto list = s.as_if<StatementList>()) {
        for (auto stmt : list->list)
            if (!scan(*stmt))
                break;
    } else
        scan(s);
}

const Symbol *plainSignal(const Expression &expr) {
    auto sym = expr.kind == ExpressionKind::NamedValue ? expr.getSymbolReference() : nullptr;
    return sym && (sym->kind == SymbolKind::Variable || sym->kind == SymbolKind::Net) ? sym
                                                                                      : nullptr;
}

void checkSelector(AdviceList &result, const ConditionalStatement &stmt, const Report &report) {
    if (!stmt.ifFalse || stmt.conditions.size() != 1 || stmt.conditions.front().pattern)
        return;
    auto &cond = stmt.conditions.front().expr->unwrapImplicitConversions();
    auto selector = plainSignal(cond);
    if (!selector || !cond.type->isFourState() || cond.type->getBitWidth() != 1)
        return;
    auto a = assignment(stmt.ifTrue);
    auto b = assignment(*stmt.ifFalse);
    if (!a || !b || a->left().getSymbolReference() != b->left().getSymbolReference() ||
        !a->left().type->isFourState() || !a->left().type->isSimpleBitVector())
        return;
    auto &left = a->right().unwrapImplicitConversions();
    auto &right = b->right().unwrapImplicitConversions();
    auto x = plainSignal(left), y = plainSignal(right);
    auto out = a->left().getSymbolReference();
    if (!x || !y || x == y || x == selector || y == selector || x == out || y == out ||
        !left.type->isSimpleBitVector() || !right.type->isSimpleBitVector())
        return;
    result.push_back(
        {"KL-RTL-006",
         cond.sourceRange.start(),
         report.local(
             "For selector X, if takes the else branch. If the true value is 1 and "
             "the false value is 0, ?: preserves X on the differing bit. Check X handling.",
             "選択信号が X なら if は else 側を選びます。真側が 1、偽側が 0 なら "
             "?: は異なるビットを X とします。未知値の扱いを確認してください。"),
         {{"selector", selector->name},
          {"target", out->name},
          {"trueSignal", x->name},
          {"falseSignal", y->name},
          {"example",
           {{"condition", "1'bx"},
            {"trueValue", 1},
            {"falseValue", 0},
            {"ifResult", 0},
            {"mergedBit", "1'bx"}}}},
         {{left.sourceRange.start(), report.local("true branch", "真の分岐")},
          {right.sourceRange.start(), report.local("false branch", "偽の分岐")}}});
}
} // namespace

AdviceList inspectCombinational(const ProceduralBlockSymbol &block, const Report &report) {
    if (block.procedureKind != ProceduralBlockKind::AlwaysComb || block.isFromAssertion)
        return {};
    AdviceList result;
    const auto &body = unwrapBlock(block.getBody());
    if (report.opts.enabled("KL-RTL-005"))
        readBeforeWrite(result, body, report);
    if (report.opts.enabled("KL-RTL-006"))
        if (auto stmt = body.as_if<ConditionalStatement>())
            checkSelector(result, *stmt, report);
    return result;
}
} // namespace kl
