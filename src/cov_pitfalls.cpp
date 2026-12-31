// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "cov_pitfalls.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CoverSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxPrinter.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Each range list is one sample. Keep alternatives grouped so even a long
// sequence with many choices does not require a Cartesian expansion.
std::optional<Advice> transition(const CoverageBinSymbol &bin, const syntax::TransSetSyntax &set,
                                 const Report &report) {
    auto &ranges = set.ranges;
    if (ranges.size() < 3)
        return {};
    SourceRange comma;
    std::vector<Strings> steps;
    std::string path;
    for (size_t i = 0; i < ranges.size(); ++i) {
        auto &items = ranges[i]->items;
        if (ranges[i]->repeat || items.empty())
            return {};
        if (i != 0 && i + 1 < ranges.size() && items.size() > 1 && !comma.start())
            comma = items.getChild(1).range();
        if (i)
            path += " → ";
        if (items.size() > 1)
            path += "{";
        auto &step = steps.emplace_back();
        for (auto item : items) {
            if (item->kind != syntax::SyntaxKind::IntegerLiteralExpression &&
                item->kind != syntax::SyntaxKind::IntegerVectorExpression &&
                item->kind != syntax::SyntaxKind::IdentifierName)
                return {};
            if (!step.empty())
                path += ", ";
            path += step.emplace_back(
                syntax::SyntaxPrinter().setIncludeTrivia(false).print(*item).str());
        }
        if (items.size() > 1)
            path += "}";
    }
    if (!comma.start())
        return {};
    if (steps.size() == 3 && steps[0].size() == 1 && steps[1].size() == 2 && steps[2].size() == 1) {
        auto route = [&](const auto &via) {
            return steps[0][0] + " → " + via + " → " + steps[2][0];
        };
        path = route(steps[1][0]) + report.local(" or ", " または ") + route(steps[1][1]);
    }
    auto message = report.local("This comma separates choices for one sample. The sequence takes ",
                                "このカンマは同じサンプルの候補を区切ります。") +
                   std::to_string(steps.size()) + report.local(" samples (", " サンプルの遷移（") +
                   path +
                   report.local("). For separate transitions, parenthesize each one.",
                                "）です。独立した遷移はそれぞれ括弧で囲んでください。");
    return Advice{"KL-COV-002",
                  comma.start(),
                  std::move(message),
                  {{"bin", bin.name}, {"sampleCount", steps.size()}, {"steps", steps}},
                  {{bin.location, report.local("transition bin", "遷移ビン")}},
                  comma.end()};
}

// IEEE 1800-2023 §40.3.1. Check the literal values after macro expansion.
constexpr int covToggle = 23;
constexpr int covHier = 11;
bool hasCode(const Expression &expr, int code) {
    auto literal = expr.unwrapImplicitConversions().as_if<IntegerLiteral>();
    return literal && !literal->getValue().hasUnknown() && literal->getValue().as<int>() == code;
}

struct Capture {
    const Symbol *variable;
    const CallExpression *call;
};

std::optional<Capture> capture(const Statement &stmt, const Scope &owner, std::string_view name) {
    auto expr = stmt.as_if<ExpressionStatement>();
    auto assign = expr ? expr->expr.as_if<AssignmentExpression>() : nullptr;
    if (!assign || !assign->isBlocking() || assign->isCompound() || assign->timingControl ||
        assign->left().kind != ExpressionKind::NamedValue)
        return {};
    auto var = assign->left().getSymbolReference();
    auto call = assign->right().unwrapImplicitConversions().as_if<CallExpression>();
    if (!var || var->kind != SymbolKind::Variable || var->getParentScope() != &owner || !call ||
        !call->isSystemCall() || call->getSubroutineName() != name || call->arguments().empty() ||
        !hasCode(*call->arguments()[0], covToggle))
        return {};
    return Capture{var, call};
}

const InstanceSymbol *measuredInstance(const Capture &read) {
    auto args = read.call->arguments();
    if (args.size() != 3 || !hasCode(*args[1], covHier))
        return nullptr;
    auto arg = args[2]->as_if<ArbitrarySymbolExpression>();
    return arg ? arg->symbol->as_if<InstanceSymbol>() : nullptr;
}

bool contains(const InstanceSymbol &measured, const Scope &owner) {
    for (auto scope = &owner; scope; scope = scope->asSymbol().getHierarchicalParent()) {
        if (scope == &measured.body)
            return true;
    }
    return false;
}

const Symbol *operand(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    return value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
}

// A task without output arguments can still write a module variable.
// Only cross a call when it is a simple display or a display-only reporter.
bool safeArguments(const CallExpression &call) {
    bool safe = true;
    auto visitor = makeVisitor([&](auto &, const AssignmentExpression &) { safe = false; },
                               [&](auto &, const CallExpression &) { safe = false; },
                               [&](auto &v, const UnaryExpression &op) {
                                   if (OpInfo::isLValue(op.op))
                                       safe = false;
                                   v.visitDefault(op);
                               });
    for (auto arg : call.arguments())
        arg->visit(visitor);
    return safe;
}

bool displayOnly(const CallExpression &call) {
    auto display = [](const CallExpression &c) {
        return c.isSystemCall() &&
               (c.getSubroutineName() == "$display" || c.getSubroutineName() == "$write");
    };
    if (call.isSystemCall())
        return display(call);
    if (call.hasOutputArgs() || call.thisClass())
        return false;
    auto sub = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!sub || sub->isVirtual())
        return false;
    auto print = [&](const Statement &stmt) {
        auto s = sequenceBody(stmt).as_if<ExpressionStatement>();
        auto c = s ? s->expr.as_if<CallExpression>() : nullptr;
        return c && display(*c) && safeArguments(*c);
    };
    auto &body = sequenceBody(sub->getBody());
    if (auto branch = body.as_if<ConditionalStatement>())
        return branch->conditions.size() == 1 && !branch->conditions.front().pattern &&
               operand(*branch->conditions.front().expr) && print(branch->ifTrue) &&
               (!branch->ifFalse || print(*branch->ifFalse));
    return print(body);
}

// Follow straight-line checks, including a comparison passed to a reporting
// routine. Stop at branches, delays, or a possible overwrite of either result.
SourceLocation comparison(std::span<const Statement *const> rest, const Symbol *first,
                          const Symbol *last) {
    auto match = [&](const Expression &expr) -> SourceLocation {
        auto cmp = expr.unwrapImplicitConversions().as_if<BinaryExpression>();
        if (!cmp || !OpInfo::isComparison(cmp->op))
            return {};
        auto left = operand(cmp->left());
        auto right = operand(cmp->right());
        if ((left == first && right == last) || (left == last && right == first))
            return cmp->opRange.start();
        return {};
    };
    for (auto stmt : rest) {
        if (auto branch = stmt->as_if<ConditionalStatement>();
            branch && branch->conditions.size() == 1)
            return match(*branch->conditions.front().expr);
        if (auto check = stmt->as_if<ImmediateAssertionStatement>())
            return match(check->cond);
        auto s = stmt->as_if<ExpressionStatement>();
        if (!s)
            break;
        if (auto assign = s->expr.as_if<AssignmentExpression>()) {
            if (auto loc = match(assign->right()))
                return loc;
            auto var = operand(assign->left());
            auto call = assign->right().unwrapImplicitConversions().as_if<CallExpression>();
            if (!var || var == first || var == last || !call || !call->isSystemCall() ||
                assign->timingControl || !safeArguments(*call) ||
                (call->getSubroutineName() != "$coverage_save" &&
                 call->getSubroutineName() != "$coverage_merge"))
                break;
        } else if (auto call = s->expr.as_if<CallExpression>()) {
            if (!safeArguments(*call))
                break;
            for (auto arg : call->arguments()) {
                if (auto loc = match(*arg))
                    return loc;
            }
            if (!displayOnly(*call))
                break;
        } else
            break;
    }
    return {};
}
} // namespace

AdviceList inspectTransitions(const CoverageBinSymbol &bin, const Report &report) {
    auto node = bin.getSyntax() ? bin.getSyntax()->as_if<syntax::CoverageBinsSyntax>() : nullptr;
    if (!node || bin.binsKind != CoverageBinSymbol::Bins || bin.isWildcard)
        return {};
    auto list = node->initializer->as_if<syntax::TransListCoverageBinInitializerSyntax>();
    AdviceList result;
    if (list) {
        for (auto set : list->sets) {
            if (auto item = transition(bin, *set, report))
                result.push_back(std::move(*item));
        }
    }
    return result;
}

AdviceList inspectMeasurement(const ProceduralBlockSymbol &block, const Report &report,
                              const std::string &instance) {
    auto owner = block.getParentScope();
    if (block.procedureKind != ProceduralBlockKind::Initial || !owner ||
        owner->asSymbol().kind != SymbolKind::InstanceBody)
        return {};
    auto body = sequenceBody(block.getBody()).as_if<StatementList>();
    if (!body)
        return {};
    AdviceList result;
    auto list = body->list;
    for (size_t i = 0; i + 3 < list.size(); ++i) {
        auto first = capture(*list[i], *owner, "$coverage_get");
        if (!first)
            continue;
        auto saved = capture(*list[i + 1], *owner, "$coverage_save");
        auto last = capture(*list[i + 2], *owner, "$coverage_get");
        auto target = measuredInstance(*first);
        if (!saved || !last || !target || target != measuredInstance(*last) ||
            !contains(*target, *owner) || first->variable == last->variable ||
            first->variable == saved->variable || saved->variable == last->variable)
            continue;
        auto loc = comparison(list.subspan(i + 3), first->variable, last->variable);
        if (!loc)
            continue;
        auto names = std::string(first->variable->name) + ", " + std::string(saved->variable->name);
        result.push_back(
            {"KL-COV-003",
             first->call->sourceRange.start(),
             report.local("Writes between the two toggle queries (",
                          "2 回のトグル数照会の間に更新する変数（") +
                 names +
                 report.local(") are inside the measured hierarchy and may affect the count. "
                              "Keep the measurement variables outside that hierarchy.",
                              "）も測定対象に含まれ、カウントに影響する可能性があります。"
                              "結果は測定対象の階層の外に保存してください。"),
             {{"target", owner == &target->body ? instance : target->getHierarchicalPath()},
              {"before", first->variable->name},
              {"saved", saved->variable->name},
              {"after", last->variable->name}},
             {{saved->call->sourceRange.start(), report.local("save status", "保存結果")},
              {last->call->sourceRange.start(), report.local("second query", "保存後の照会")},
              {loc, report.local("comparison", "比較")}},
             invocationRange(*first->call).end()});
    }
    return result;
}
} // namespace kl
