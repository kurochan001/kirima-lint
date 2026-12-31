// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "sva_formal.h"
#include <algorithm>
#include <slang/ast/Compilation.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
struct Literal {
    const Symbol *signal;
    bool positive;
    SourceRange range;
};

struct Obligation {
    const Symbol *clock;
    const SignalEventControl *event;
    const Expression *expr;
    std::vector<Literal> terms;
    bool forbidsGroup = false;
    std::string_view implication;
    const VariableSymbol *initialGuard = nullptr;
};

const Symbol *scalar(const Expression &e, const InstanceBodySymbol &body) {
    if (e.kind != ExpressionKind::NamedValue || !e.type->isSimpleBitVector() ||
        e.type->getBitWidth() != 1)
        return nullptr;
    auto s = e.getSymbolReference();
    return s && s->getParentScope() == &body &&
                   (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net)
               ? s
               : nullptr;
}

// In x && complex, x is required even when the other term is opaque.
// Inside !(x && complex) every term must be understood to justify a conflict.
bool collect(const Expression &e, const InstanceBodySymbol &body, std::vector<Literal> &terms) {
    const auto &value = e.unwrapImplicitConversions();
    if (auto op = value.as_if<BinaryExpression>(); op && op->op == BinaryOperator::LogicalAnd) {
        bool left = collect(op->left(), body, terms);
        bool right = collect(op->right(), body, terms);
        return left && right;
    }
    auto neg = value.as_if<UnaryExpression>();
    if (neg && neg->op != UnaryOperator::LogicalNot)
        return false;
    auto s = scalar(neg ? neg->operand().unwrapImplicitConversions() : value, body);
    if (!s)
        return false;
    terms.push_back({s, !neg, value.sourceRange});
    return true;
}

// Initial reset idiom: !at_start || !rst_n. A declaration initializer
// is evidence of intent, not proof of the value at the first sample.
bool initialConstraint(const BinaryExpression &either, const InstanceBodySymbol &body,
                       Obligation &item) {
    std::vector<Literal> guard;
    if (!collect(either.left(), body, guard) || guard.size() != 1 || guard[0].positive ||
        !collect(either.right(), body, item.terms) || item.terms.size() != 1 ||
        item.terms[0].positive || guard[0].signal == item.terms[0].signal)
        return false;
    auto var = guard[0].signal->as_if<VariableSymbol>();
    auto init = var ? var->getInitializer() : nullptr;
    if (!init)
        return false;
    const auto &value = init->unwrapImplicitConversions();
    if (auto n = value.as_if<IntegerLiteral>()) {
        if (n->getValue().as<uint32_t>() != 1)
            return false;
    } else if (auto fill = value.as_if<UnbasedUnsizedIntegerLiteral>()) {
        auto bit = fill->getLiteralValue();
        if (bit.isUnknown() || !bool(bit))
            return false;
    } else {
        return false;
    }
    item.initialGuard = var;
    return true;
}

std::optional<Obligation> extract(const ConcurrentAssertionStatement &stmt,
                                  const InstanceBodySymbol &body) {
    auto spec = stmt.propertySpec.as_if<ClockingAssertionExpr>();
    auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    auto clock = scalar(event->expr.unwrapImplicitConversions(), body);
    if (!clock)
        return {};
    auto goal = &spec->expr;
    std::string_view implication;
    if (stmt.assertionKind == AssertionKind::Assert) {
        auto imp = goal->as_if<BinaryAssertionExpr>();
        if (!imp || (imp->op != BinaryAssertionOperator::OverlappedImplication &&
                     imp->op != BinaryAssertionOperator::NonOverlappedImplication))
            return {};
        implication = imp->op == BinaryAssertionOperator::OverlappedImplication ? "|->" : "|=>";
        goal = &imp->left;
    }
    auto simple = goal->as_if<SimpleAssertionExpr>();
    if (!simple || simple->repetition)
        return {};
    const auto &value = simple->expr.unwrapImplicitConversions();
    Obligation item{clock, event, &value, {}, false, implication};
    if (stmt.assertionKind == AssertionKind::Assume) {
        if (auto either = value.as_if<BinaryExpression>();
            either && either->op == BinaryOperator::LogicalOr) {
            if (!initialConstraint(*either, body, item))
                return {};
            return item;
        }
        auto neg = value.as_if<UnaryExpression>();
        if (neg && neg->op == UnaryOperator::LogicalNot) {
            auto group = neg->operand().unwrapImplicitConversions().as_if<BinaryExpression>();
            if (group && group->op == BinaryOperator::LogicalAnd) {
                if (!collect(*group, body, item.terms))
                    return {};
                item.forbidsGroup = true;
                return item;
            }
        }
    }
    collect(value, body, item.terms);
    if (item.terms.empty())
        return {};
    return item;
}

struct Conflict {
    SourceRange site;
    Strings forbidden;
};

std::string name(const Literal &term) {
    return (term.positive ? "" : "!") + std::string(term.signal->name);
}

// Compare only one sampled instant. Neither state transitions nor the
// reachability of an auxiliary condition are inferred here.
std::optional<Conflict> excludes(const Obligation &assume, const Obligation &target) {
    if (assume.clock != target.clock || assume.event->edge != target.event->edge ||
        (assume.forbidsGroup && target.forbidsGroup))
        return {};
    if (target.initialGuard && !assume.forbidsGroup &&
        std::any_of(assume.terms.begin(), assume.terms.end(), [&](const Literal &lit) {
            return lit.signal == target.initialGuard && !lit.positive;
        }))
        return {};
    if (assume.forbidsGroup || target.forbidsGroup) {
        const auto &ban = assume.forbidsGroup ? assume : target;
        const auto &need = assume.forbidsGroup ? target : assume;
        Strings forbidden;
        const Literal *first = nullptr;
        for (const auto &lit : ban.terms) {
            auto match = std::find_if(need.terms.begin(), need.terms.end(), [&](const auto &t) {
                return t.signal == lit.signal && t.positive == lit.positive;
            });
            if (match == need.terms.end())
                return {};
            if (!first)
                first = &*match;
            forbidden.push_back(name(lit));
        }
        return Conflict{target.forbidsGroup ? target.expr->sourceRange : first->range,
                        std::move(forbidden)};
    }
    for (const auto &lit : target.terms)
        for (const auto &required : assume.terms)
            if (lit.signal == required.signal && lit.positive != required.positive)
                return Conflict{lit.range, {name(lit)}};
    return {};
}

Advice describe(const Obligation &assume, const Obligation &target, const Conflict &conflict,
                const Report &report, const std::string &id) {
    auto clock = std::string(target.event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ") +
                 std::string(target.clock->name);
    auto kind = id == "KL-SVA-007"           ? "assumption"
                : target.implication.empty() ? "cover"
                                             : "antecedent";
    Json evidence = {{"clock", clock}, {"target", kind}, {"forbidden", conflict.forbidden}};
    std::string message;
    if (target.initialGuard) {
        evidence["initialOnly"] = true;
        evidence["initialGuard"] = target.initialGuard->name;
        message = report.local("If ", "最初のサンプルで ") +
                  std::string(target.initialGuard->name) +
                  report.local(" still holds its initial 1 at the first sample, these assumptions "
                               "conflict. Check the initial constraint.",
                               " が初期値 1 のままなら二つの前提が矛盾します。"
                               "初期条件の制約を確認してください。");
    } else if (id == "KL-SVA-007")
        message = report.local("These assumptions require incompatible values at the same edge. "
                               "Check that the formal environment allows a legal sample.",
                               "同じエッジで二つの前提が矛盾します。フォーマル検証で許される"
                               "入力があるか確認してください。");
    else if (id == "KL-SVA-006")
        message = report.local("This assumption excludes the cover target at every sampled edge. "
                               "Check the constraint and the intended stimulus.",
                               "この前提を適用すると、各サンプルでカバー目標が除外されます。"
                               "制約と想定する刺激を確認してください。");
    else {
        evidence["implication"] = target.implication;
        message = report.local("This assumption prevents the antecedent from matching. "
                               "Check for a vacuous assertion and cover the trigger separately.",
                               "この前提を適用すると前件が成立せず、含意が空虚に成功します。"
                               "前件だけのカバーで発火の有無を確認してください。");
    }
    Advice item{id,
                conflict.site.start(),
                std::move(message),
                std::move(evidence),
                {{assume.expr->sourceRange.start(),
                  report.local("constraining assumption", "制約となる前提")},
                 {target.event->sourceRange.start(),
                  report.local("sampling event", "サンプリングイベント")}},
                conflict.site.end()};
    if (target.initialGuard)
        item.related.emplace_back(target.initialGuard->location,
                                  report.local("initial marker", "初期状態を示す変数"));
    return item;
}
} // namespace

AdviceList inspectSvaConstraints(const InstanceBodySymbol &body, const Report &report) {
    if (body.getCompilation().getDefaultDisable(body))
        return {};
    std::vector<Obligation> assumptions, targets;
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (!proc.isFromAssertion)
            continue;
        auto stmt = sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>();
        if (!stmt)
            continue;
        auto kind = stmt->assertionKind;
        if (kind != AssertionKind::Assume &&
            !(kind == AssertionKind::Assert && report.opts.enabled("KL-SVA-005")) &&
            !(kind == AssertionKind::CoverProperty && report.opts.enabled("KL-SVA-006")))
            continue;
        if (auto item = extract(*stmt, body)) {
            if (item->initialGuard && !report.opts.enabled("KL-SVA-007"))
                continue;
            const bool unconditional = kind == AssertionKind::Assume && !item->initialGuard;
            (unconditional ? assumptions : targets).push_back(std::move(*item));
        }
    }

    AdviceList result;
    // An inconsistent clock domain produces one actionable conflict instead
    // of a separate vacuity warning for every property in that domain.
    std::set<std::pair<const Symbol *, EdgeKind>> inconsistent;
    if (report.opts.enabled("KL-SVA-007")) {
        for (size_t i = 0; i < assumptions.size(); ++i) {
            auto &later = assumptions[i];
            for (size_t j = 0; j < i; ++j) {
                if (auto conflict = excludes(assumptions[j], later)) {
                    if (inconsistent.emplace(later.clock, later.event->edge).second)
                        result.push_back(
                            describe(assumptions[j], later, *conflict, report, "KL-SVA-007"));
                    break;
                }
            }
        }
    }
    for (const auto &target : targets) {
        if (inconsistent.contains({target.clock, target.event->edge}))
            continue;
        for (const auto &assume : assumptions) {
            if (auto conflict = excludes(assume, target)) {
                const auto id = target.initialGuard          ? "KL-SVA-007"
                                : target.implication.empty() ? "KL-SVA-006"
                                                             : "KL-SVA-005";
                result.push_back(describe(assume, target, *conflict, report, id));
                break;
            }
        }
    }
    return result;
}
} // namespace kl
