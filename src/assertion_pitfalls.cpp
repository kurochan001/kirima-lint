// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "assertion_pitfalls.h"
#include <slang/ast/Compilation.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Recognize only a direct !$isunknown test alongside the one-hot check.
// Other compound conditions may deliberately allow or reject X/Z.
const Expression *knownArgument(const Expression &expr) {
    auto neg = expr.unwrapImplicitConversions().as_if<UnaryExpression>();
    if (!neg || neg->op != UnaryOperator::LogicalNot)
        return nullptr;
    auto test = neg->operand().unwrapImplicitConversions().as_if<CallExpression>();
    if (!test || !test->isSystemCall() || test->getSubroutineName() != "$isunknown" ||
        test->arguments().size() != 1)
        return nullptr;
    return &test->arguments()[0]->unwrapImplicitConversions();
}

AdviceList onehotCondition(const Expression &cond, bool concurrent, const Report &report) {
    const auto *expr = &cond.unwrapImplicitConversions();
    const Expression *guard = nullptr;
    if (auto both = expr->as_if<BinaryExpression>()) {
        if (both->op != BinaryOperator::LogicalAnd)
            return {};
        if ((guard = knownArgument(both->left())))
            expr = &both->right().unwrapImplicitConversions();
        else if ((guard = knownArgument(both->right())))
            expr = &both->left().unwrapImplicitConversions();
        else
            return {};
    }
    auto call = expr->as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->arguments().size() != 1)
        return {};
    auto op = call->getSubroutineName();
    if (op != "$onehot" && op != "$onehot0")
        return {};
    const auto &arg = call->arguments()[0]->unwrapImplicitConversions();
    auto signal = arg.kind == ExpressionKind::NamedValue ? arg.getSymbolReference() : nullptr;
    if (!signal ||
        (signal->kind != SymbolKind::Variable && signal->kind != SymbolKind::Net &&
         signal->kind != SymbolKind::FormalArgument) ||
        !arg.type->isIntegral() || !arg.type->isFourState())
        return {};
    auto width = arg.type->getBitWidth();
    // A scalar X has no set bit and therefore cannot pass $onehot (§20.9).
    if (width < 2 && op == "$onehot")
        return {};
    if (guard) {
        if (guard->kind != ExpressionKind::NamedValue &&
            guard->kind != ExpressionKind::ElementSelect &&
            guard->kind != ExpressionKind::RangeSelect)
            return {};
        if (guard->getSymbolReference() == signal && guard->type->getBitWidth() >= width)
            return {};
    }
    std::string name(signal->name);
    Json evidence = {{"function", op},
                     {"signal", name},
                     {"width", width},
                     {"fourState", true},
                     {"assertion", concurrent ? "concurrent" : "immediate"}};
    auto message =
        std::string(op) + report.local(" counts only ones and can pass with X/Z.",
                                       " は 1 の個数で判定するため X/Z があっても成立します。");
    // Illustrate the operator, without assuming reachability or building a
    // large string for an arbitrarily wide bus.
    if (!guard && width && width <= 32 && arg.type->isSimpleBitVector()) {
        std::string bits(width, '0');
        auto x = width >= 3 ? width - 2 : width - 1;
        bits[x] = 'x';
        if (op == "$onehot")
            bits[x - 1] = '1';
        auto example = std::to_string(width) + "'b" + bits;
        evidence["example"] = {{"value", example}, {"result", true}};
        message += report.local(" For example, ", " 例　") + name + " = " + example +
                   report.local(".", "。");
    }
    message +=
        report.local(" To reject unknowns, also check ", "未知値を禁止する場合は同じ値に対して ") +
        "!$isunknown(" + name + ")" + report.local(".", " も確認してください。");
    return {{"KL-SVA-003",
             call->sourceRange.start(),
             std::move(message),
             std::move(evidence),
             {{signal->location, report.local("signal declaration", "信号の宣言")}},
             invocationRange(*call).end()}};
}

// A straight-line prefix is enough to demonstrate a Postponed write. Stop
// before control flow, timing controls and calls with unknown effects.
const Expression *firstModuleWrite(const Statement &body) {
    const auto &seq = sequenceBody(body);
    const Statement *single[] = {&seq};
    std::span<const Statement *const> statements(single);
    if (auto list = seq.as_if<StatementList>())
        statements = list->list;
    for (auto stmt : statements) {
        if (stmt->kind == StatementKind::VariableDeclaration || stmt->kind == StatementKind::Empty)
            continue;
        auto expr = stmt->as_if<ExpressionStatement>();
        if (!expr)
            break;
        const Expression *lhs = nullptr;
        if (auto assign = expr->expr.as_if<AssignmentExpression>();
            assign && !assign->timingControl)
            lhs = &assign->left();
        else if (auto op = expr->expr.as_if<UnaryExpression>(); op && OpInfo::isLValue(op->op))
            lhs = &op->operand();
        else if (auto call = expr->expr.as_if<CallExpression>();
                 call && call->isSystemCall() && call->getSubroutineName() == "$display")
            continue;
        else
            break;
        auto target = lhs->getSymbolReference();
        if (!target || target->kind != SymbolKind::Variable || !target->getParentScope())
            continue;
        auto module = target->getParentScope()->asSymbol().as_if<InstanceBodySymbol>();
        if (module && module->getDefinition().definitionKind == DefinitionKind::Module)
            return lhs;
    }
    return nullptr;
}

void checkAction(const Statement *action, bool pass, const Report &report, AdviceList &result) {
    auto stmt = action ? sequenceBody(*action).as_if<ExpressionStatement>() : nullptr;
    auto call = stmt ? stmt->expr.as_if<CallExpression>() : nullptr;
    if (!call || call->isSystemCall() || call->thisClass())
        return;
    auto sub = std::get<const SubroutineSymbol *>(call->subroutine);
    if (!sub || sub->isVirtual() || !sub->getParentScope() ||
        sub->getParentScope()->asSymbol().kind != SymbolKind::InstanceBody)
        return;
    auto lhs = firstModuleWrite(sub->getBody());
    if (!lhs)
        return;
    auto target = lhs->getSymbolReference();
    auto message = report.local("This assert final action writes module variable ",
                                "assert final の動作からモジュール変数 ") +
                   std::string(target->name) +
                   report.local(". Writes are prohibited in the Postponed region.",
                                " に書き込みます。Postponed 領域での書き込みは禁止されています。");
    result.push_back(
        {"KL-SVA-004",
         call->sourceRange.start(),
         std::move(message),
         {{"action", pass ? "pass" : "fail"},
          {"region", "Postponed"},
          {"subroutine", sub->name},
          {"variable", target->name}},
         {{lhs->sourceRange.start(), report.local("variable write", "変数への書き込み")},
          {target->location, report.local("module variable", "モジュール変数の宣言")},
          {sub->location, report.local("called subroutine", "呼び出し先の宣言")}},
         invocationRange(*call).end()});
}
} // namespace

AdviceList inspectOnehot(const ConcurrentAssertionStatement &stmt, const Report &report) {
    if (stmt.assertionKind != AssertionKind::Assert)
        return {};
    auto clock = stmt.propertySpec.as_if<ClockingAssertionExpr>();
    auto simple = clock ? clock->expr.as_if<SimpleAssertionExpr>() : nullptr;
    if (!simple || simple->repetition)
        return {};
    return onehotCondition(simple->expr, true, report);
}

AdviceList inspectImmediate(const ImmediateAssertionStatement &stmt, const Report &report) {
    if (stmt.assertionKind != AssertionKind::Assert)
        return {};
    AdviceList result;
    if (report.opts.enabled("KL-SVA-003"))
        result = onehotCondition(stmt.cond, false, report);
    if (stmt.isFinal && report.opts.enabled("KL-SVA-004")) {
        checkAction(stmt.ifTrue, true, report, result);
        checkAction(stmt.ifFalse, false, report, result);
    }
    return result;
}

AdviceList inspectProcessInit(const VariableSymbol &var, const Report &report) {
    if (var.lifetime != VariableLifetime::Static ||
        (var.kind != SymbolKind::Variable && var.kind != SymbolKind::ClassProperty))
        return {};
    auto init = var.getInitializer();
    auto call = init ? init->unwrapImplicitConversions().as_if<CallExpression>() : nullptr;
    if (!call || call->isSystemCall())
        return {};
    // Compare the resolved owner with the built-in package, including when
    // process was imported or reached through a typedef.
    auto method = std::get<const SubroutineSymbol *>(call->subroutine);
    if (!method || method->name != "self" || !method->getParentScope())
        return {};
    auto owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    if (!owner || owner->name != "process" ||
        owner->getParentScope() != &method->getCompilation().getStdPackage())
        return {};
    return {{"KL-TB-010",
             call->sourceRange.start(),
             report.local("Static initialization calls process::self() before initial and always "
                          "start. Assign the handle in the running process.",
                          "静的初期化で initial や always の開始前に process::self() を呼びます。"
                          "ハンドルは対象のプロセスの実行文で代入してください。"),
             {{"variable", var.name}, {"lifetime", "static"}, {"method", "std::process::self"}},
             {{var.location, report.local("static variable", "静的変数の宣言")}},
             invocationRange(*call).end()}};
}
} // namespace kl
