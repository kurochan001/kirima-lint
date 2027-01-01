// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "soc.h"
#include <algorithm>
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *scalar(const Expression &expr) {
    const auto &v = expr.unwrapImplicitConversions();
    if (v.kind != ExpressionKind::NamedValue || !v.type->isSimpleBitVector() ||
        v.type->getBitWidth() != 1)
        return nullptr;
    auto sym = v.getSymbolReference();
    return sym && (sym->kind == SymbolKind::Net || sym->kind == SymbolKind::Variable) ? sym
                                                                                      : nullptr;
}

const Expression *negated(const Expression &expr) {
    auto neg = expr.unwrapImplicitConversions().as_if<UnaryExpression>();
    return neg && neg->op == UnaryOperator::LogicalNot ? &neg->operand().unwrapImplicitConversions()
                                                       : nullptr;
}

struct Edge {
    const Symbol *clock;
    EdgeKind kind;
    bool operator==(const Edge &) const = default;
    std::string text() const {
        return std::string(kind == EdgeKind::PosEdge ? "posedge " : "negedge ") +
               std::string(clock->name);
    }
};

std::optional<Edge> edgeOf(const TimingControl &timing) {
    auto ev = timing.as_if<SignalEventControl>();
    if (!ev || ev->iffCondition || (ev->edge != EdgeKind::PosEdge && ev->edge != EdgeKind::NegEdge))
        return {};
    if (auto clock = scalar(ev->expr))
        return Edge{clock, ev->edge};
    return {};
}

const CallExpression *systemCall(const Statement &s) {
    auto line = sequenceBody(s).as_if<ExpressionStatement>();
    auto call = line ? line->expr.as_if<CallExpression>() : nullptr;
    return call && call->isSystemCall() ? call : nullptr;
}

struct Property {
    Edge edge;
    const Symbol *disable;
    bool disableLow;
    const Symbol *response;
    bool idle;
    SourceRange site;
    const BinaryAssertionExpr &imp;
    const CallExpression *action;
};

std::optional<Property> extract(const ProceduralBlockSymbol &proc) {
    auto stmt = sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>();
    if (!stmt || stmt->assertionKind != AssertionKind::Assert)
        return {};
    auto spec = stmt->propertySpec.as_if<ClockingAssertionExpr>();
    auto edge = spec ? edgeOf(spec->clocking) : std::nullopt;
    if (!edge)
        return {};
    // IEEE 1800-2023 16.15. An explicit disable iff replaces the default.
    auto guard = spec->expr.as_if<DisableIffAssertionExpr>();
    auto scope = proc.getParentScope();
    auto condition = guard ? &guard->condition : scope->getCompilation().getDefaultDisable(*scope);
    auto inverse = condition ? negated(*condition) : nullptr;
    auto disable = condition ? scalar(inverse ? *inverse : *condition) : nullptr;
    if (condition && !disable)
        return {};
    auto imp = (guard ? guard->expr : spec->expr).as_if<BinaryAssertionExpr>();
    if (!imp || (imp->op != BinaryAssertionOperator::NonOverlappedImplication &&
                 imp->op != BinaryAssertionOperator::OverlappedImplication))
        return {};
    auto right = imp->right.as_if<SimpleAssertionExpr>();
    if (!right || right->repetition)
        return {};
    auto neg = negated(right->expr);
    auto response = scalar(neg ? *neg : right->expr);
    if (!response || response == edge->clock || response == disable)
        return {};
    auto action = stmt->ifFalse ? systemCall(*stmt->ifFalse) : nullptr;
    if (action) {
        auto name = action->getSubroutineName();
        if (name != "$display" && name != "$error" && name != "$warning" && name != "$info" &&
            name != "$fatal")
            action = nullptr;
    }
    return Property{*edge,    disable,        inverse != nullptr,
                    response, neg != nullptr, right->expr.sourceRange,
                    *imp,     action};
}

struct Bus {
    const Symbol *request;
    const Symbol *grant;
    const Property &property;
};

// IEEE 1800-2023 16.12. A nonoverlapped implication says nothing about
// cycles where its antecedent did not match. Only infer the intended pair
// for a named request/grant/valid channel with one-cycle latency.
std::optional<Bus> channel(const Property &p) {
    if (p.imp.op != BinaryAssertionOperator::NonOverlappedImplication)
        return {};
    auto lhs = p.imp.left.as_if<SimpleAssertionExpr>();
    if (!lhs || lhs->repetition)
        return {};
    auto neg = negated(lhs->expr);
    auto both = (neg ? *neg : lhs->expr.unwrapImplicitConversions()).as_if<BinaryExpression>();
    if (!both)
        return {};
    const Expression *a = &both->left(), *b = &both->right();
    if (p.idle && !neg && both->op == BinaryOperator::LogicalOr) {
        a = negated(*a);
        b = negated(*b);
        if (!a || !b)
            return {};
    } else if (both->op != BinaryOperator::LogicalAnd || p.idle != (neg != nullptr))
        return {};
    auto request = scalar(*a), grant = scalar(*b);
    if (!request || !grant || request == p.edge.clock || grant == p.edge.clock ||
        request == p.disable || grant == p.disable)
        return {};
    auto prefix = p.response->name;
    if (prefix != "valid" && !prefix.ends_with("_valid"))
        return {};
    prefix.remove_suffix(5);
    auto req = std::string(prefix) + "req", gnt = std::string(prefix) + "gnt";
    if (request->name == gnt)
        std::swap(request, grant);
    if (request->name != req || grant->name != gnt)
        return {};
    return Bus{request, grant, p};
}

void checkPairs(const std::vector<Property> &properties, const Report &report, AdviceList &out) {
    std::vector<Bus> buses;
    for (auto &p : properties)
        if (auto bus = channel(p))
            buses.push_back(*bus);
    for (auto &bus : buses) {
        auto &p = bus.property;
        auto complement = [&](const Bus &other) {
            auto &q = other.property;
            return p.idle != q.idle && p.edge == q.edge && p.disable == q.disable &&
                   p.disableLow == q.disableLow && p.response == q.response &&
                   bus.request == other.request && bus.grant == other.grant;
        };
        if (std::any_of(buses.begin(), buses.end(), complement))
            continue;
        auto message =
            p.idle
                ? report.local(
                      "This property checks for unexpected responses only. For a fixed "
                      "one-cycle bus, also check for a response after every accepted request.",
                      "要求を受理しなかった場合の余分な応答だけを検査しています。"
                      "1 サイクル固定応答なら、受理後の応答漏れも検査してください。")
                : report.local(
                      "This property checks for missing responses only. For a fixed "
                      "one-cycle bus, also check for extra responses after idle cycles.",
                      "受理後の応答漏れだけを検査しています。1 サイクル固定応答なら、"
                      "要求を受理しなかった次のサイクルに余分な応答がないかも検査してください。");
        out.push_back({"KL-SVA-018",
                       p.site.start(),
                       std::move(message),
                       {{"clock", p.edge.text()},
                        {"request", bus.request->name},
                        {"grant", bus.grant->name},
                        {"response", p.response->name},
                        {"missingCheck", p.idle ? "accepted" : "idle"}},
                       {{p.imp.left.as<SimpleAssertionExpr>().expr.sourceRange.start(),
                         report.local("checked condition", "検査している前件")}},
                       p.site.end()});
    }
}

// Direct mismatch comparisons, including an OR of multiple bus checks.
// Avoid traversing helper calls, clocks, equality comparisons or unrelated guards.
bool mismatch(const Expression &expr, const Symbol *signal) {
    auto op = expr.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!op)
        return false;
    if (op->op == BinaryOperator::LogicalOr)
        return mismatch(op->left(), signal) || mismatch(op->right(), signal);
    if (op->op != BinaryOperator::CaseInequality && op->op != BinaryOperator::Inequality)
        return false;
    return (scalar(op->left()) == signal) != (scalar(op->right()) == signal);
}

// IEEE 1800-2023 4.4 and 16. A #0 delay in a module resumes in Inactive,
// still before the assertion action in Reactive. Do not follow a nonzero
// delay, a wait or any call that could suspend the monitor.
struct Monitor {
    Edge edge;
    const std::vector<Property> &properties;
    const Report &report;
    AdviceList &out;
    std::vector<std::pair<const Symbol *, bool>> guards;

    bool disabled(const Property &p) const {
        return p.disable && std::any_of(guards.begin(), guards.end(), [&](const auto &g) {
                   return g.first == p.disable && g.second == p.disableLow;
               });
    }

    bool visit(const Statement &s, const Property *pending = nullptr) {
        const auto &body = sequenceBody(s);
        if (auto seq = body.as_if<StatementList>()) {
            for (auto item : seq->list)
                if (!visit(*item, pending))
                    return false;
            return true;
        }
        if (auto timed = body.as_if<TimedStatement>()) {
            auto delay = timed->timing.as_if<DelayControl>();
            auto literal = delay ? delay->expr.as_if<IntegerLiteral>() : nullptr;
            return literal && literal->getValue().as<uint64_t>() == 0 &&
                   visit(timed->stmt, pending);
        }
        if (auto branch = body.as_if<ConditionalStatement>()) {
            if (branch->conditions.size() != 1 || branch->conditions.front().pattern)
                return false;
            auto &condition = *branch->conditions.front().expr;
            auto match = pending;
            auto neg = negated(condition);
            auto gate = scalar(neg ? *neg : condition);
            if (gate)
                guards.emplace_back(gate, neg != nullptr);
            for (auto &p : properties) {
                if (p.action && p.edge == edge && !disabled(p) && mismatch(condition, p.response)) {
                    match = &p;
                    break;
                }
            }
            bool active = visit(branch->ifTrue, match);
            if (branch->ifFalse) {
                if (gate)
                    guards.back().second = !guards.back().second;
                active &= visit(*branch->ifFalse, pending);
            }
            if (gate)
                guards.pop_back();
            return active;
        }
        if (auto call = systemCall(body)) {
            auto name = call->getSubroutineName();
            if (pending && name == "$finish" && !disabled(*pending)) {
                auto site = invocationRange(*call);
                out.push_back(
                    {"KL-TB-030",
                     site.start(),
                     report.local(
                         "$finish can terminate this edge before the assertion reports "
                         "its failure. Let the assertion action run before ending the test.",
                         "同じエッジのアサーションが失敗を報告する前に $finish する"
                         "可能性があります。報告処理を待ってから終了してください。"),
                     {{"clock", edge.text()},
                      {"signal", pending->response->name},
                      {"action", pending->action->getSubroutineName()}},
                     {{pending->action->sourceRange.start(),
                       report.local("assertion failure action", "アサーションの失敗時の動作")}},
                     site.end()});
            }
            return name == "$display" || name == "$info" || name == "$warning";
        }
        if (auto line = body.as_if<ExpressionStatement>()) {
            auto assign = line->expr.as_if<AssignmentExpression>();
            return assign && !assign->timingControl;
        }
        return body.kind == StatementKind::Empty;
    }
};
} // namespace

AdviceList inspectSocMonitor(const InstanceBodySymbol &body, const Report &report) {
    AdviceList out;
    std::vector<Property> properties;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>())
        if (proc.isFromAssertion)
            if (auto p = extract(proc))
                properties.push_back(*p);
    if (report.opts.enabled("KL-SVA-018"))
        checkPairs(properties, report, out);
    if (properties.empty() || !report.opts.enabled("KL-TB-030"))
        return out;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (proc.procedureKind != ProceduralBlockKind::Always || proc.isFromAssertion)
            continue;
        auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
        if (!timed)
            continue;
        if (auto edge = edgeOf(timed->timing))
            Monitor{*edge, properties, report, out, {}}.visit(timed->stmt);
    }
    return out;
}
} // namespace kl
