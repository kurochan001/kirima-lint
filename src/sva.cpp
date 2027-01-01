// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <algorithm>
#include <slang/ast/Compilation.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/LoopStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Consider only a direct operand of an unconditional comparison. A sequence
// delay or implication can establish history before this expression runs.
void inspectPast(const Expression &operand, const SignalEventControl &event,
                 const std::string &clock, const Report &report, AdviceList &result) {
    auto call = operand.unwrapImplicitConversions().as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->getSubroutineName() != "$past")
        return;
    auto args = call->arguments();
    if (args.empty() || args.size() > 2)
        return;
    auto &arg = args[0]->unwrapImplicitConversions();
    auto sampled = arg.kind == ExpressionKind::NamedValue ? arg.getSymbolReference() : nullptr;
    if (!sampled || !arg.type->isIntegral() ||
        (sampled->kind != SymbolKind::Net && sampled->kind != SymbolKind::Variable))
        return;
    uint32_t depth = 1;
    if (args.size() == 2) {
        auto literal = args[1]->unwrapImplicitConversions().as_if<IntegerLiteral>();
        if (!literal || literal->getValue().hasUnknown())
            return;
        depth = literal->getValue().as<uint32_t>().value_or(0);
        if (!depth)
            return;
    }
    auto message =
        report.local("Check the first samples of ", "最初のサンプルを確認してください　") + clock +
        report.local(". $past needs prior clock ticks: ", "。$past が参照する履歴の深さは ") +
        std::to_string(depth) +
        report.local(". Check the initial sampled value or gate on valid history.",
                     " です。初期のサンプル値または履歴の有効条件を確認してください。");
    result.push_back(
        {"KL-SVA-001",
         call->sourceRange.start(),
         std::move(message),
         {{"clock", clock},
          {"sampledSignal", sampled->name},
          {"depth", depth},
          {"fourState", arg.type->isFourState()},
          {"disableIff", false}},
         {{event.sourceRange.start(), report.local("sampling event", "サンプリングイベント")},
          {sampled->location, report.local("sampled signal", "参照する信号")}},
         invocationRange(*call).end()});
}

// IEEE 1800-2023 16.14.6. A branch around a procedural assertion gates each
// attempt, for example until $past has valid history.
bool unconditional(const Statement &body, const ConcurrentAssertionStatement &target) {
    if (&body == &target)
        return true;
    if (auto timed = body.as_if<TimedStatement>())
        return unconditional(timed->stmt, target);
    if (auto block = body.as_if<BlockStatement>())
        return unconditional(block->body, target);
    if (auto loop = body.as_if<ForLoopStatement>())
        return unconditional(loop->body, target);
    if (auto list = body.as_if<StatementList>())
        return std::any_of(list->list.begin(), list->list.end(),
                           [&](auto item) { return unconditional(*item, target); });
    return false;
}
} // namespace

AdviceList inspectProperty(const ConcurrentAssertionStatement &stmt,
                           const ProceduralBlockSymbol &block, const Report &report) {
    if (stmt.assertionKind != AssertionKind::Assert)
        return {};
    // IEEE 1800-2023 16.15. The default applies like an explicit disable iff.
    auto scope = block.getParentScope();
    if (scope && scope->getCompilation().getDefaultDisable(*scope))
        return {};
    if (!block.isFromAssertion && !unconditional(block.getBody(), stmt))
        return {};
    auto clocking = stmt.propertySpec.as_if<ClockingAssertionExpr>();
    if (!clocking)
        return {};
    auto event = clocking->clocking.as_if<SignalEventControl>();
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    const auto &value = event->expr.unwrapImplicitConversions();
    const auto *signal =
        value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
    if (!signal)
        return {};
    auto clock = std::string(event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ") +
                 std::string(signal->name);
    AdviceList result;
    if (report.opts.enabled("KL-SVA-001")) {
        auto simple = clocking->expr.as_if<SimpleAssertionExpr>();
        if (simple && !simple->repetition) {
            auto cmp = simple->expr.unwrapImplicitConversions().as_if<BinaryExpression>();
            if (cmp && OpInfo::isComparison(cmp->op)) {
                inspectPast(cmp->left(), *event, clock, report, result);
                inspectPast(cmp->right(), *event, clock, report, result);
            }
        }
    }
    if (report.opts.enabled("KL-SVA-002")) {
        auto imp = clocking->expr.as_if<BinaryAssertionExpr>();
        if (!imp || (imp->op != BinaryAssertionOperator::OverlappedImplication &&
                     imp->op != BinaryAssertionOperator::NonOverlappedImplication))
            return result;
        auto left = imp->left.as_if<SimpleAssertionExpr>();
        if (!left || left->repetition)
            return result;
        // False sequences already have slang's seq-no-match warning.
        auto constant = left->expr.getConstant();
        if (constant && constant->isInteger() && !constant->hasUnknown() && constant->isTrue()) {
            result.push_back(
                {"KL-SVA-002",
                 left->expr.sourceRange.start(),
                 report.local("The antecedent is constant true. Check whether the consequent "
                              "should be required for every sampling event.",
                              "前件は定数の真です。各サンプリングイベントで後件を"
                              "要求する意図か確認してください。"),
                 {{"clock", clock},
                  {"antecedent", true},
                  {"disableIff", false},
                  {"implication",
                   imp->op == BinaryAssertionOperator::OverlappedImplication ? "|->" : "|=>"}},
                 {{event->sourceRange.start(),
                   report.local("sampling event", "サンプリングイベント")},
                  {imp->opRange.start(), report.local("implication", "含意演算子")}}});
        }
    }
    return result;
}
} // namespace kl
