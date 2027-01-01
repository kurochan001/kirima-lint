// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "evaluated.h"
#include "handbook.h"
#include "runtime_checks.h"
#include <algorithm>
#include <iterator>
#include <slang/ast/EvalContext.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// $error, $fatal or a task of this module that calls one of them directly.
struct Failure : ASTVisitor<Failure, VisitFlags::Statements | VisitFlags::Expressions> {
    const CallExpression *call = nullptr;
    int depth;
    explicit Failure(int depth = 0) : depth(depth) {}
    void handle(const CallExpression &expr) {
        if (call)
            return;
        if (expr.isSystemCall()) {
            auto name = expr.getSubroutineName();
            if (name == "$error" || name == "$fatal")
                call = &expr;
        } else if (depth < 2) {
            Failure nested(depth + 1);
            std::get<const SubroutineSymbol *>(expr.subroutine)->getBody().visit(nested);
            if (nested.call)
                call = &expr;
        }
    }
};

const CallExpression *failureIn(const Statement &stmt) {
    Failure scan;
    stmt.visit(scan);
    return scan.call;
}

// Four-state outputs of the child instances, by the connected signal.
std::set<const Symbol *> childOutputs(const InstanceBodySymbol &body) {
    struct Children : ASTVisitor<Children, VisitFlags::AllGood> {
        std::set<const Symbol *> found;
        void handle(const GenerateBlockSymbol &block) {
            if (!block.isUninstantiated)
                visitDefault(block);
        }
        void handle(const InstanceSymbol &child) {
            for (auto conn : child.getPortConnections()) {
                auto port = conn->port.as_if<PortSymbol>();
                auto expr = port && port->direction == ArgumentDirection::Out
                                ? conn->getExpression()
                                : nullptr;
                if (!expr || !port->getType().isFourState())
                    continue;
                if (auto assign = expr->as_if<AssignmentExpression>())
                    expr = &assign->left();
                if (auto signal = wholeSignal(*expr); signal && signal->getType().isFourState())
                    found.insert(signal);
            }
        }
    } scan;
    body.visit(scan);
    return std::move(scan.found);
}

// The child outputs that each signal or testbench variable takes its value from.
using Origins = std::map<const Symbol *, std::set<const Symbol *>>;

// The operands that can carry X from a child output. Four-state equality,
// $isunknown and a conversion to a two-state type all remove X.
struct Source : ASTVisitor<Source, VisitFlags::Expressions> {
    const Origins &origins;
    std::set<const Symbol *> signals;
    const Symbol *through = nullptr;
    explicit Source(const Origins &origins) : origins(origins) {}
    void handle(const ConversionExpression &expr) {
        if (expr.type->isFourState() || !expr.type->isIntegral())
            visitDefault(expr);
    }
    void handle(const BinaryExpression &expr) {
        if (expr.op != BinaryOperator::CaseEquality && expr.op != BinaryOperator::CaseInequality)
            visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        if (call.getSubroutineName() != "$isunknown")
            visitEvaluated(call, *this);
    }
    void handle(const NamedValueExpression &expr) {
        auto it = origins.find(&expr.symbol);
        if (it == origins.end() || it->second.empty())
            return;
        signals.insert(it->second.begin(), it->second.end());
        if (!through)
            through = &expr.symbol;
    }
};

Source sourceOf(const Expression &expr, const Origins &origins) {
    Source scan(origins);
    expr.visit(scan);
    return scan;
}

// out !== expected and ^out === 1'bx reject an unknown output. A comparison
// with a copy of the same output does not, since both sides are unknown.
struct KnownChecks : ModuleVisitor<KnownChecks> {
    using ModuleVisitor::handle;
    Origins origins;
    std::set<const Symbol *> checked;
    bool changed = false;

    void handle(const AssignmentExpression &expr) {
        visitDefault(expr);
        auto target = wholeSignal(expr.left());
        if (!target)
            return;
        auto source = sourceOf(expr.right(), origins);
        if (source.signals.empty())
            return;
        auto &known = origins[target];
        auto size = known.size();
        known.insert(source.signals.begin(), source.signals.end());
        changed |= known.size() != size;
    }
    void handle(const BinaryExpression &expr) {
        if (expr.op == BinaryOperator::CaseEquality || expr.op == BinaryOperator::CaseInequality) {
            auto left = sourceOf(expr.left(), origins).signals;
            auto right = sourceOf(expr.right(), origins).signals;
            std::set_symmetric_difference(left.begin(), left.end(), right.begin(), right.end(),
                                          std::inserter(checked, checked.end()));
        }
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        if (call.getSubroutineName() == "$isunknown" && !call.arguments().empty())
            checked.merge(sourceOf(*call.arguments()[0], origins).signals);
        visitDefault(call);
    }
};

struct UnknownLimits : ModuleVisitor<UnknownLimits> {
    using ModuleVisitor::handle;
    const Report &report;
    const std::set<const Symbol *> &checked;
    Origins origins;
    AdviceList result;
    UnknownLimits(const Report &report, const std::set<const Symbol *> &checked)
        : report(report), checked(checked) {}

    // Follow the last blocking assignment before the condition, in order.
    void handle(const StatementList &list) {
        auto saved = origins;
        for (auto item : list.list)
            item->visit(*this);
        origins = std::move(saved);
    }
    void handle(const AssignmentExpression &expr) {
        auto target = wholeSignal(expr.left());
        if (!target || !expr.isBlocking() || expr.isCompound() || !target->getType().isIntegral())
            return;
        auto source = sourceOf(expr.right(), origins);
        if (source.through && target->getType().isFourState())
            origins[target] = std::move(source.signals);
        else if (auto it = origins.find(target);
                 it != origins.end() && !it->second.contains(target))
            origins.erase(it);
    }

    // The first declared output that no other test rejects when it is unknown.
    const Symbol *unchecked(const Source &source) const {
        const Symbol *first = nullptr;
        for (auto signal : source.signals)
            if (!checked.contains(signal) && (!first || signal->location < first->location))
                first = signal;
        return first;
    }

    // X in the limit makes the whole condition unknown unless another term is
    // true. IEEE 1800-2023 12.4 takes the else branch for an unknown condition.
    const BinaryExpression *limit(const Expression &expr) const {
        auto &value = expr.unwrapImplicitConversions();
        if (auto unary = value.as_if<UnaryExpression>())
            return unary->op == UnaryOperator::LogicalNot ? limit(unary->operand()) : nullptr;
        auto binary = value.as_if<BinaryExpression>();
        if (!binary)
            return nullptr;
        if (binary->op == BinaryOperator::LogicalAnd || binary->op == BinaryOperator::LogicalOr) {
            auto left = limit(binary->left());
            return left ? left : limit(binary->right());
        }
        if (!OpInfo::isRelational(binary->op))
            return nullptr;
        return unchecked(sourceOf(*binary, origins)) ? binary : nullptr;
    }

    void handle(const ConditionalStatement &stmt) {
        auto compare = stmt.conditions.size() == 1 && !stmt.conditions.front().pattern
                           ? limit(*stmt.conditions.front().expr)
                           : nullptr;
        if (auto failure = compare ? failureIn(stmt.ifTrue) : nullptr) {
            auto source = sourceOf(*compare, origins);
            auto signal = unchecked(source);
            auto range = compare->sourceRange;
            result.push_back(
                {"KL-TB-031",
                 range.start(),
                 report.local("An unknown output makes this comparison unknown, and the failure "
                              "branch is skipped. Reject X separately, for example with "
                              "$isunknown.",
                              "出力が X だと比較結果も不定になり、失敗側の分岐に入りません。"
                              "$isunknown などで X を別に不合格にしてください。"),
                 {{"operator", OpInfo::getText(compare->op)},
                  {"signal", signal->name},
                  {"compared", source.through->name}},
                 {{signal->location, report.local("instance output", "インスタンスの出力")},
                  {failure->sourceRange.start(), report.local("failure report", "不合格の報告")}},
                 range.end()});
        }
        visitDefault(stmt);
    }
};

// Keep only parameters that an instance can override. Look through local
// parameters, which follow them.
struct Overridable : ASTVisitor<Overridable, VisitFlags::Expressions> {
    std::set<const ParameterSymbol *> found;
    std::set<const Symbol *> visited;
    void handle(const NamedValueExpression &expr) {
        auto param = expr.symbol.as_if<ParameterSymbol>();
        if (!param || !visited.insert(param).second)
            return;
        if (!param->isLocalParam())
            found.insert(param);
        else if (auto init = param->getInitializer())
            init->visit(*this);
    }
};

bool literalRange(const VariableSymbol &vector) {
    auto syntax = vector.getDeclaredType()->getTypeSyntax();
    if (!syntax || !vector.getType().isSimpleBitVector())
        return false;
    struct Names : syntax::SyntaxVisitor<Names> {
        bool found = false;
        void handle(const syntax::NameSyntax &) { found = true; }
        void handle(const syntax::NamedTypeSyntax &) { found = true; }
    } names;
    syntax->visit(names);
    return !names.found;
}

bool growing(const Expression &expr) {
    auto &value = withoutCasts(expr);
    if (auto binary = value.as_if<BinaryExpression>()) {
        if (binary->op == BinaryOperator::Subtract)
            return growing(binary->left()) &&
                   withoutCasts(binary->right()).kind == ExpressionKind::IntegerLiteral;
        return (binary->op == BinaryOperator::Add || binary->op == BinaryOperator::Multiply) &&
               growing(binary->left()) && growing(binary->right());
    }
    return value.kind == ExpressionKind::NamedValue || value.kind == ExpressionKind::IntegerLiteral;
}

struct FixedVectors : ModuleVisitor<FixedVectors> {
    using ModuleVisitor::handle;
    struct Use {
        const Expression *site;
        int64_t highest;
        std::set<const ParameterSymbol *> parameters;
    };
    struct Loop {
        const ValueSymbol *index;
        const Expression *limit;
        bool inclusive;
    };
    std::vector<Loop> loops;
    std::map<const VariableSymbol *, Use> uses;
    std::set<const ParameterSymbol *> guarded;

    void handle(const ForLoopStatement &stmt) {
        auto stop = stmt.stopExpr ? stmt.stopExpr->as_if<BinaryExpression>() : nullptr;
        auto index = stop && (stop->op == BinaryOperator::LessThan ||
                              stop->op == BinaryOperator::LessThanEqual)
                         ? wholeSignal(stop->left())
                         : nullptr;
        if (index)
            loops.push_back({index, &stop->right(), stop->op == BinaryOperator::LessThanEqual});
        stmt.body.visit(*this);
        if (index)
            loops.pop_back();
    }
    // A check that rejects unsupported parameter values keeps the vector wide
    // enough, whether it runs at elaboration or at time zero.
    void handle(const ConditionalStatement &stmt) {
        if (failureIn(stmt.ifTrue) || (stmt.ifFalse && failureIn(*stmt.ifFalse)))
            for (auto &condition : stmt.conditions)
                guard(*condition.expr);
        visitDefault(stmt);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.membersOfType<ElabSystemTaskSymbol>().empty())
            if (auto condition = block.getConditionExpression())
                guard(*condition);
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void guard(const Expression &expr) {
        auto &value = withoutCasts(expr);
        auto binary = value.as_if<BinaryExpression>();
        if (!binary || !(OpInfo::isComparison(binary->op) || OpInfo::isShortCircuit(binary->op)))
            return;
        // A comparison of simulation data is not a limit on the configuration.
        bool data = false;
        value.visitSymbolReferences([&](const Expression &, const Symbol &symbol) {
            data |= symbol.kind != SymbolKind::Parameter;
        });
        if (data)
            return;
        Overridable scan;
        value.visit(scan);
        guarded.insert(scan.found.begin(), scan.found.end());
    }

    void inspect(const Expression &value, const Expression &index, int64_t bits,
                 const Expression &site) {
        auto signal = wholeSignal(value);
        auto vector = signal ? signal->as_if<VariableSymbol>() : nullptr;
        if (!vector || !growing(index) || uses.contains(vector) || !literalRange(*vector))
            return;
        auto range = vector->getType().getFixedRange();
        if (range.right != 0 || !range.isDescending())
            return;
        // Each loop stops at the value its own parameters allow.
        Overridable scan;
        index.visit(scan);
        EvalContext ctx(*vector, EvalFlags::IsScript);
        ctx.pushEmptyFrame();
        for (auto &loop : loops) {
            auto last = loop.limit->eval(ctx);
            if (!last.isInteger() || last.hasUnknown())
                return;
            auto number = last.integer().as<int64_t>();
            if (!number)
                return;
            auto width = loop.index->getType().getBitWidth();
            ctx.createLocal(loop.index, SVInt(width, uint64_t(*number - !loop.inclusive),
                                              loop.index->getType().isSigned()));
            bool used = false;
            index.visitSymbolReferences(
                [&](const Expression &, const Symbol &symbol) { used |= &symbol == loop.index; });
            if (used)
                loop.limit->visit(scan);
        }
        auto top = index.eval(ctx);
        if (scan.found.empty() || !top.isInteger() || top.hasUnknown())
            return;
        auto number = top.integer().as<int64_t>();
        // The last selected bit meets the end of the vector exactly, or passes
        // it already. A vector with spare bits may be a deliberate maximum.
        if (number && *number + bits - 1 >= range.left)
            uses.emplace(vector, Use{&site, *number + bits - 1, scan.found});
    }
    void handle(const RangeSelectExpression &expr) {
        if (expr.getSelectionKind() == RangeSelectionKind::IndexedUp) {
            EvalContext ctx(ASTContext(*scope, LookupLocation::max));
            auto width = expr.right().eval(ctx);
            if (width.isInteger() && !width.hasUnknown())
                if (auto bits = width.integer().as<int64_t>())
                    inspect(expr.value(), expr.left(), *bits, expr);
        } else if (expr.getSelectionKind() == RangeSelectionKind::Simple)
            inspect(expr.value(), expr.left(), 1, expr);
        visitDefault(expr);
    }
    void handle(const ElementSelectExpression &expr) {
        inspect(expr.value(), expr.selector(), 1, expr);
        visitDefault(expr);
    }
    const Scope *scope = nullptr;
};

// Whether a sampled term requires the active level of the reset.
std::optional<bool> resetLevel(const Expression &expr, const AsyncReset &reset) {
    auto value = &expr.unwrapImplicitConversions();
    bool high = true;
    if (auto unary = value->as_if<UnaryExpression>()) {
        if (unary->op != UnaryOperator::LogicalNot && unary->op != UnaryOperator::BitwiseNot)
            return {};
        high = false;
        value = &unary->operand().unwrapImplicitConversions();
    }
    if (value->kind != ExpressionKind::NamedValue || value->getSymbolReference() != reset.signal)
        return {};
    return high != reset.activeLow;
}

std::optional<bool> resetTerm(const AssertionExpr &term, const AsyncReset &reset, bool &release) {
    auto atom = term.as_if<SimpleAssertionExpr>();
    if (!atom || atom->repetition)
        return {};
    auto &value = atom->expr.unwrapImplicitConversions();
    if (auto call = value.as_if<CallExpression>();
        call && call->isSystemCall() && call->arguments().size() == 1) {
        // The release follows the initial reset in the same way as a level.
        auto edge = reset.activeLow ? "$rose" : "$fell";
        auto &argument = call->arguments()[0]->unwrapImplicitConversions();
        if (call->getSubroutineName() != edge || argument.getSymbolReference() != reset.signal)
            return {};
        release = true;
        return false;
    }
    return resetLevel(atom->expr, reset);
}
} // namespace

AdviceList inspectUnknownLimit(const InstanceBodySymbol &body, const Report &report) {
    auto outputs = childOutputs(body);
    if (outputs.empty())
        return {};
    KnownChecks known;
    for (auto signal : outputs)
        known.origins[signal].insert(signal);
    do {
        known.changed = false;
        known.checked.clear();
        body.visit(known);
    } while (known.changed);
    UnknownLimits scan(report, known.checked);
    for (auto signal : outputs)
        scan.origins[signal].insert(signal);
    body.visit(scan);
    return std::move(scan.result);
}

// IEEE 1800-2023 11.5.1. Bits selected outside the vector read as X and
// writes to them are ignored. The declaration does not follow the parameters.
AdviceList inspectFixedVector(const InstanceBodySymbol &body, const Report &report) {
    FixedVectors scan;
    scan.scope = &body;
    body.visit(scan);
    AdviceList result;
    for (auto &[vector, use] : scan.uses) {
        if (std::any_of(use.parameters.begin(), use.parameters.end(),
                        [&](auto param) { return scan.guarded.contains(param); }))
            continue;
        Strings names;
        for (auto param : use.parameters)
            names.emplace_back(param->name);
        std::sort(names.begin(), names.end());
        auto range = use.site->sourceRange;
        result.push_back(
            {"KL-TB-032",
             range.start(),
             report.local("The index grows with module parameters, but the vector has a fixed "
                          "width. A larger configuration selects bits that do not exist. Derive "
                          "the width from the same parameters.",
                          "添字はパラメーターに応じて大きくなりますが、ベクタの幅は固定です。"
                          "構成を大きくすると存在しないビットを選びます。"
                          "幅も同じパラメーターから求めてください。"),
             {{"vector", vector->name},
              {"width", vector->getType().getBitWidth()},
              {"highestBit", use.highest},
              {"parameters", names}},
             {{vector->location, report.local("fixed-width declaration", "固定幅の宣言")}},
             range.end()});
    }
    return result;
}

// IEEE 1800-2023 16.14.3. A cover counts any match, including the reset that
// every run starts with.
AdviceList inspectStartupCover(const InstanceBodySymbol &body, const Report &report) {
    std::vector<AsyncReset> resets;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>())
        if (auto reset = clockedReset(proc, body))
            if (std::none_of(resets.begin(), resets.end(),
                             [&](auto &other) { return other.signal == reset->signal; }))
                resets.push_back(*reset);
    AdviceList result;
    auto add = [&](const AsyncReset &reset, std::string_view form, SourceRange range) {
        result.push_back(
            {"KL-COV-012",
             range.start(),
             report.local("The reset at the start of a run already matches this cover. It does "
                          "not show a reset during operation. Require normal operation first.",
                          "この cover は起動時のリセットだけで成立します。動作中のリセットを試した"
                          "ことは示せません。先に通常動作を要求してください。"),
             {{"reset", reset.signal->name}, {"activeLow", reset.activeLow}, {"form", form}},
             {{reset.site, report.local("register reset", "レジスタのリセット")}},
             range.end()});
    };
    const bool disabled = body.getCompilation().getDefaultDisable(body);
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        auto &stmt = sequenceBody(proc.getBody());
        if (auto timed = stmt.as_if<TimedStatement>(); timed && !proc.isFromAssertion) {
            auto cover = sequenceBody(timed->stmt).as_if<ImmediateAssertionStatement>();
            if (!cover || cover->assertionKind != AssertionKind::CoverProperty ||
                !timed->timing.as_if<SignalEventControl>())
                continue;
            for (auto &reset : resets)
                if (resetLevel(cover->cond, reset).value_or(false))
                    add(reset, "level", cover->cond.sourceRange);
            continue;
        }
        auto cover = stmt.as_if<ConcurrentAssertionStatement>();
        auto spec = cover && (cover->assertionKind == AssertionKind::CoverProperty ||
                              cover->assertionKind == AssertionKind::CoverSequence)
                        ? cover->propertySpec.as_if<ClockingAssertionExpr>()
                        : nullptr;
        if (!spec || disabled || !spec->expr.syntax)
            continue;
        std::vector<const AssertionExpr *> terms{&spec->expr};
        if (auto chain = spec->expr.as_if<SequenceConcatExpr>()) {
            terms.clear();
            for (auto &element : chain->elements)
                terms.push_back(element.sequence);
        }
        for (auto &reset : resets) {
            // Accept reset samples followed by released ones. A released
            // sample first needs a run that has already left the reset.
            bool released = false, starts = false, matches = true;
            for (auto term : terms) {
                bool release = false;
                auto level = resetTerm(*term, reset, release);
                if (!level || (*level && released)) {
                    matches = false;
                    break;
                }
                starts |= *level || release;
                if (!*level) {
                    matches = starts;
                    released = true;
                    if (!matches)
                        break;
                }
            }
            if (matches && starts)
                add(reset, released ? "release" : "level", spec->expr.syntax->sourceRange());
        }
    }
    return result;
}
} // namespace kl
