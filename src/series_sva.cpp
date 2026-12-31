// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *signal(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    auto s = value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
    return s && (s->kind == SymbolKind::Net || s->kind == SymbolKind::Variable) ? s : nullptr;
}

// IEEE 1800-2023 16.5.1. In a module-level concurrent property the operand
// of a const cast is read at evaluation. Procedural assertions have their own
// capture rules (16.14.6). Do not apply this check to them or to disable iff.
struct Sampling : ASTVisitor<Sampling, VisitFlags::Expressions> {
    const Report &report;
    AdviceList &result;
    bool compare;
    bool repeatable = true;

    Sampling(const Report &report, AdviceList &result)
        : report(report), result(result), compare(report.opts.enabled("KL-SVA-013")) {}

    void inspect(const Expression &arg, const Expression &other, std::string_view context) {
        auto cast = arg.unwrapImplicitConversions().as_if<ConversionExpression>();
        if (!cast || !cast->isConstCast)
            return;
        auto current = signal(cast->operand());
        if (!current)
            return;
        Json evidence = {{"context", context}, {"currentSignal", current->name}};
        if (context == "comparison") {
            auto sampled = signal(other);
            if (!sampled)
                return;
            evidence["sampledSignal"] = sampled->name;
        }
        auto message =
            context == "comparison"
                ? report.local("This comparison mixes a current value from const' with a sampled "
                               "value. Check which instant each operand should use.",
                               "const' の現在値とサンプル値を比較しています。"
                               "両辺で参照したい時点を確認してください。")
                : report.local("A const' cast in a sampled-value function reads the current value. "
                               "Remove the cast to use the sampled signal.",
                               "サンプル値関数の const' は現在値を読みます。"
                               "サンプルした信号が必要ならキャストを外してください。");
        auto span = cast->sourceRange;
        result.push_back(
            {"KL-SVA-013",
             span.start(),
             std::move(message),
             std::move(evidence),
             {{other.sourceRange.start(),
               context == "comparison" ? report.local("sampled operand", "サンプル値のオペランド")
                                       : report.local("sampled-value function", "サンプル値関数")}},
             span.end()});
    }

    void handle(const BinaryExpression &expr) {
        if (compare && OpInfo::isComparison(expr.op)) {
            inspect(expr.left(), expr.right(), "comparison");
            inspect(expr.right(), expr.left(), "comparison");
        }
        visitDefault(expr);
    }

    void handle(const CallExpression &call) {
        // Matching call syntax alone cannot establish that two evaluations
        // of a function return the same value.
        repeatable = false;
        if (!compare || !call.isSystemCall() || call.arguments().empty())
            return;
        auto name = call.getSubroutineName();
        if (name == "$sampled" || name == "$past")
            inspect(*call.arguments()[0], call, name);
    }

    void handle(const ConversionExpression &expr) {
        if (expr.isConstCast)
            repeatable = false;
        else
            visitDefault(expr);
    }

    void handle(const AssertionInstanceExpression &) { repeatable = false; }
    void handle(const ClockingAssertionExpr &) { repeatable = false; }
    void handle(const DisableIffAssertionExpr &) { repeatable = false; }
    void handle(const AbortAssertionExpr &) { repeatable = false; }
};

struct Property {
    const ConcurrentAssertionStatement *statement;
    const SignalEventControl *event;
    const Symbol *clock;
    bool disabled;
};
} // namespace

AdviceList inspectSeriesSva(const InstanceBodySymbol &body, const Report &report) {
    AdviceList result;
    std::vector<Property> assumptions, assertions;
    const bool duplicates = report.opts.enabled("KL-SVA-016");
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (!proc.isFromAssertion)
            continue;
        auto stmt = sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>();
        if (!stmt)
            continue;
        auto spec = stmt->propertySpec.as_if<ClockingAssertionExpr>();
        auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
        if (!event || event->iffCondition ||
            (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
            continue;
        auto clk = signal(event->expr);
        if (!clk || !event->expr.type->isIntegral() || event->expr.type->getBitWidth() != 1)
            continue;
        auto disable = spec->expr.as_if<DisableIffAssertionExpr>();
        Sampling scan(report, result);
        (disable ? disable->expr : spec->expr).visit(scan);
        if (!duplicates || !scan.repeatable)
            continue;
        if (disable) {
            auto guard = &disable->condition.unwrapImplicitConversions();
            if (auto neg = guard->as_if<UnaryExpression>();
                neg && neg->op == UnaryOperator::LogicalNot)
                guard = &neg->operand();
            if (!signal(*guard))
                continue;
        }
        Property item{stmt, event, clk, disable != nullptr};
        if (stmt->assertionKind == AssertionKind::Assume)
            assumptions.push_back(item);
        else if (stmt->assertionKind == AssertionKind::Assert)
            assertions.push_back(item);
    }
    for (const auto &target : assertions) {
        for (const auto &assume : assumptions) {
            // Compare the entire bound specification, including clock edge,
            // disable polarity, sequence delays and symbol identity.
            if (target.clock != assume.clock ||
                !target.statement->propertySpec.isEquivalentTo(assume.statement->propertySpec))
                continue;
            auto span = target.statement->sourceRange;
            auto clock =
                std::string(target.event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ") +
                std::string(target.clock->name);
            result.push_back(
                {"KL-SVA-016",
                 span.start(),
                 report.local("This assertion repeats an assumption. Check the property "
                              "without that assumption to test the design independently.",
                              "検証したい条件と同じ内容を前提にしています。"
                              "この前提を外して設計が条件を満たすか確認してください。"),
                 {{"clock", clock}, {"disableIff", target.disabled}},
                 {{assume.statement->sourceRange.start(),
                   report.local("matching assumption", "同じ条件の前提")}},
                 span.end()});
            break;
        }
    }
    return result;
}

// IEEE 1800-2023 16.9.3. Use the right bound, not a hard-coded bit 0.
// For expressions without a simple declared range, report just the width.
AdviceList inspectSeriesEdge(const CallExpression &call, const Report &report) {
    if (!call.isSystemCall() || call.arguments().empty())
        return {};
    auto name = call.getSubroutineName();
    if (name != "$rose" && name != "$fell")
        return {};
    auto &arg = call.arguments()[0]->unwrapImplicitConversions();
    if (!arg.type->isIntegral() || arg.type->getBitWidth() < 2)
        return {};
    EvalContext ctx(std::get<1>(call.subroutine).scope->asSymbol());
    if (arg.eval(ctx).isInteger())
        return {};
    auto span = arg.sourceRange;
    Json evidence = {{"function", name}, {"width", arg.type->getBitWidth()}};
    auto message = std::string(name) + report.local(" checks only the least significant bit",
                                                    " が調べるのは最下位ビットだけです");
    if (auto s = signal(arg); s && arg.type->isSimpleBitVector()) {
        auto index = arg.type->getFixedRange().right;
        evidence["signal"] = s->name;
        evidence["lsbIndex"] = index;
        message += " (" + std::string(s->name) + "[" + std::to_string(index) + "])";
    }
    message += report.local(
        ". Select one bit explicitly or use $changed to detect any change.",
        "。1 ビットを明示するか、任意の変化を調べる場合は $changed を使ってください。");
    return {{"KL-SVA-014",
             span.start(),
             std::move(message),
             std::move(evidence),
             {{call.sourceRange.start(), report.local("edge function", "エッジ検出関数")}},
             span.end()}};
}
} // namespace kl
