// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "unr.h"
#include <algorithm>
#include <slang/ast/Compilation.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/types/Type.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Restrict the comparison to side-effect-free sampled predicates. Index by
// referenced symbols, then compare exact bound trees, including conversions.
bool collect(const Expression &expr, std::vector<const Symbol *> &names) {
    const auto &e = expr.unwrapImplicitConversions();
    if (!e.type->isIntegral())
        return false;
    if (e.kind == ExpressionKind::NamedValue) {
        auto s = e.getSymbolReference();
        if (!s)
            return false;
        if (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net)
            names.push_back(s);
        else if (s->kind != SymbolKind::EnumValue && s->kind != SymbolKind::Parameter)
            return false;
        return true;
    }
    if (auto op = e.as_if<UnaryExpression>())
        return op->op == UnaryOperator::LogicalNot && collect(op->operand(), names);
    if (auto op = e.as_if<BinaryExpression>()) {
        using Op = BinaryOperator;
        return (op->op == Op::LogicalAnd || op->op == Op::LogicalOr || op->op == Op::Equality ||
                op->op == Op::Inequality) &&
               collect(op->left(), names) && collect(op->right(), names);
    }
    return e.kind == ExpressionKind::IntegerLiteral ||
           e.kind == ExpressionKind::UnbasedUnsizedIntegerLiteral;
}

struct Sample {
    std::string_view name;
    SourceLocation site;
    const Expression *condition;
};
} // namespace

AdviceList inspectRepeatedCovers(const InstanceBodySymbol &body, const Report &report) {
    if (body.getCompilation().getDefaultDisable(body))
        return {};
    using Key = std::tuple<const Symbol *, EdgeKind, std::vector<const Symbol *>>;
    std::map<Key, std::vector<Sample>> groups;
    AdviceList result;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (!proc.isFromAssertion || !proc.getSyntax())
            continue;
        auto member = proc.getSyntax()->as_if<syntax::ConcurrentAssertionMemberSyntax>();
        if (!member || !member->statement->label)
            continue;
        auto stmt = sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>();
        if (!stmt || stmt->assertionKind != AssertionKind::CoverProperty ||
            (stmt->ifTrue && stmt->ifTrue->kind != StatementKind::Empty))
            continue;
        auto spec = stmt->propertySpec.as_if<ClockingAssertionExpr>();
        auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
        if (!event || event->iffCondition ||
            (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
            continue;
        const auto &clk = event->expr.unwrapImplicitConversions();
        auto clock = clk.kind == ExpressionKind::NamedValue ? clk.getSymbolReference() : nullptr;
        auto term = spec->expr.as_if<SimpleAssertionExpr>();
        if (!clock || !clk.type->isIntegral() || clk.type->getBitWidth() != 1 || !term ||
            term->repetition)
            continue;
        std::vector<const Symbol *> names;
        if (!collect(term->expr, names) || names.empty())
            continue;
        auto &group = groups[Key{clock, event->edge, std::move(names)}];
        auto token = member->statement->label->name;
        auto earlier = std::find_if(group.begin(), group.end(), [&](const Sample &sample) {
            return term->expr.isEquivalentTo(*sample.condition);
        });
        if (earlier == group.end()) {
            group.push_back({token.valueText(), token.location(), &term->expr});
            continue;
        }

        const auto edge = event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ";
        result.push_back(
            {"KL-COV-006",
             token.location(),
             report.local("This label samples the same predicate as ", "このラベルの測定条件は ") +
                 std::string(earlier->name) +
                 report.local(
                     ". Check the mapping before counting separate coverage goals.",
                     " と同じです。別のカバレッジ目標として数える前に対応表を確認してください。"),
             {{"clock", std::string(edge) + std::string(clock->name)},
              {"firstLabel", earlier->name},
              {"label", token.valueText()}},
             {{earlier->site, report.local("same sampled predicate", "同じ測定条件のラベル")}},
             token.range().end()});
    }
    return result;
}
} // namespace kl
