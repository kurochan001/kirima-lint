// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include "evaluated.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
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
const AssignmentExpression *assignment(const Statement &s) {
    auto stmt = sequenceBody(s).as_if<ExpressionStatement>();
    auto assign = stmt ? stmt->expr.as_if<AssignmentExpression>() : nullptr;
    if (!assign || assign->isNonBlocking() || assign->timingControl || assign->isCompound() ||
        assign->left().kind != ExpressionKind::NamedValue || !assign->left().getSymbolReference())
        return nullptr;
    return assign;
}

// Keep only direct reads and bitwise expressions. Calls, index expressions
// and nested assignments could change the value or make a read conditional.
bool directReads(const Expression &expr, const Symbol &target, SourceRange &firstRead) {
    const auto &value = expr.unwrapImplicitConversions();
    if (value.kind == ExpressionKind::NamedValue) {
        if (!firstRead.start() && value.getSymbolReference() == &target)
            firstRead = value.sourceRange;
        return true;
    }
    if (auto binary = value.as_if<BinaryExpression>(); binary && OpInfo::isBitwise(binary->op))
        return directReads(binary->left(), target, firstRead) &&
               directReads(binary->right(), target, firstRead);
    if (auto unary = value.as_if<UnaryExpression>();
        unary && unary->op == UnaryOperator::BitwiseNot)
        return directReads(unary->operand(), target, firstRead);
    return value.kind == ExpressionKind::IntegerLiteral ||
           value.kind == ExpressionKind::UnbasedUnsizedIntegerLiteral;
}

void inspectConditionalWrite(AdviceList &result, const Statement &s, const Context &ctx,
                             const ProceduralBlockSymbol &block,
                             const analysis::AnalysisManager &manager) {
    auto list = s.as_if<StatementList>();
    if (!list || list->list.size() < 2)
        return;
    auto branch = list->list.front()->as_if<ConditionalStatement>();
    if (!branch || branch->ifFalse || branch->conditions.size() != 1 ||
        branch->conditions.front().pattern)
        return;
    auto &condition = branch->conditions.front().expr->unwrapImplicitConversions();
    auto selector = condition.getSymbolReference();
    auto write = assignment(branch->ifTrue);
    if (!write || condition.kind != ExpressionKind::NamedValue || !selector ||
        !condition.type->isIntegral() || condition.type->getBitWidth() != 1 ||
        (selector->kind != SymbolKind::Net && selector->kind != SymbolKind::Variable))
        return;
    auto target = write->left().getSymbolReference()->as_if<VariableSymbol>();
    auto parent = block.getParentScope();
    if (!target || target == selector || !parent ||
        parent->asSymbol().kind != SymbolKind::InstanceBody || target->getParentScope() != parent ||
        selector->getParentScope() != parent || target->getInitializer() ||
        !target->getType().isSimpleBitVector())
        return;
    auto drivers = manager.getDrivers(*target);
    if (drivers.empty() || std::any_of(drivers.begin(), drivers.end(), [&](const auto *driver) {
            return driver->containingSymbol != &block ||
                   driver->flags != analysis::DriverFlags::None;
        }))
        return;

    // With the guard false there has been no write to this variable. Inspect
    // each RHS before its blocking LHS, stopping at the first unconditional
    // write. Require that write so incomplete-assignment diagnostics stay separate.
    SourceRange read;
    if (!directReads(write->right(), *target, read) || read.start())
        return;
    for (auto stmt : list->list.subspan(1)) {
        auto next = assignment(*stmt);
        if (!next || !directReads(next->right(), *target, read))
            return;
        if (next->left().getSymbolReference() != target)
            continue;
        if (!read.start())
            return;
        auto initial = write->left().sourceRange.start();
        auto overwrite = next->left().sourceRange.start();
        for (auto site : {condition.sourceRange.start(), initial, read.start(), overwrite})
            if (ctx.sm.isMacroLoc(site) || !ctx.matchesRole(site, "rtl"))
                return;
        auto &report = ctx.report;
        result.push_back(
            {"KL-RTL-014",
             read.start(),
             report.local("With the guard at 0, this read precedes the first assignment to the "
                          "variable in this execution of always_comb. Check the default value.",
                          "条件が 0 のとき、今回の always_comb で最初に代入する前に"
                          "この変数を読みます。既定値を確認してください。"),
             {{"variable", target->name},
              {"selector", selector->name},
              {"selectorValue", "1'b0"},
              {"process", "always_comb"}},
             {{condition.sourceRange.start(), report.local("guard", "分岐条件")},
              {initial, report.local("skipped assignment", "実行しない代入")},
              {overwrite, report.local("first write on this path", "この経路で最初の代入")}},
             read.end()});
        return;
    }
}

struct FirstRead : ASTVisitor<FirstRead, VisitFlags::Expressions> {
    const Symbol &target;
    SourceLocation site;
    explicit FirstRead(const Symbol &target) : target(target) {}
    void handle(const ValueExpressionBase &expr) {
        if (!site && &expr.symbol == &target)
            site = expr.sourceRange.start();
    }
    void handle(const CallExpression &call) { visitEvaluated(call, *this); }
};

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
        FirstRead read(*target);
        assign->right().visit(read);
        if (read.site) {
            result.push_back(
                {"KL-RTL-005",
                 read.site,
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

AdviceList inspectCombinational(const ProceduralBlockSymbol &block, const Context &ctx,
                                const analysis::AnalysisManager &manager) {
    const auto &report = ctx.report;
    if (block.procedureKind != ProceduralBlockKind::AlwaysComb || block.isFromAssertion)
        return {};
    AdviceList result;
    const auto &body = sequenceBody(block.getBody());
    if (report.opts.enabled("KL-RTL-014"))
        inspectConditionalWrite(result, body, ctx, block, manager);
    if (report.opts.enabled("KL-RTL-005"))
        readBeforeWrite(result, body, report);
    if (report.opts.enabled("KL-RTL-006"))
        if (auto stmt = body.as_if<ConditionalStatement>())
            checkSelector(result, *stmt, report);
    return result;
}
} // namespace kl
