// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "semantics.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::optional<double> constantReal(const Expression &expr, const Scope &scope) {
    EvalContext ctx(scope.asSymbol());
    auto value = expr.eval(ctx);
    if (!value || (value.isInteger() && value.integer().hasUnknown()))
        return std::nullopt;
    auto real = value.convertToReal();
    return real.isReal() ? std::optional(double(real.real())) : std::nullopt;
}

std::optional<int64_t> constantInt(const Expression &expr, const Scope &scope) {
    EvalContext ctx(scope.asSymbol());
    auto value = expr.eval(ctx);
    return value.isInteger() ? value.integer().as<int64_t>() : std::nullopt;
}

struct Delays : ASTVisitor<Delays, VisitFlags::AllGood> {
    const Scope &scope;
    const Report &report;
    AdviceList &result;
    Delays(const Scope &scope, const Report &report, AdviceList &result)
        : scope(scope), report(report), result(result) {}

    // IEEE 1800-2023 9.4.1 and 11.4.3. Both operands are integers, so the
    // quotient loses its fraction before the delay is scaled to time units.
    struct Divisions : ASTVisitor<Divisions, VisitFlags::Expressions> {
        Delays &owner;
        bool found = false;
        explicit Divisions(Delays &owner) : owner(owner) {}
        void handle(const CallExpression &) {}
        void handle(const BinaryExpression &expr) {
            if (!found && expr.op == BinaryOperator::Divide && expr.type->isIntegral()) {
                auto left = constantInt(expr.left(), owner.scope);
                auto right = constantInt(expr.right(), owner.scope);
                if (left && right && *right && *left % *right) {
                    found = true;
                    owner.division(expr, *left, *right);
                    return;
                }
            }
            visitDefault(expr);
        }
    };

    void division(const BinaryExpression &expr, int64_t left, int64_t right) {
        result.push_back(
            {"KL-TB-036",
             expr.sourceRange.start(),
             report.local("Integer division drops the fraction of this delay. Use a real operand "
                          "and enough time precision, or choose a divisible value.",
                          "整数同士の除算により、この遅延の端数が失われます。"
                          "実数の値と十分な時間精度を使うか、割り切れる値にしてください。"),
             {{"dividend", left},
              {"divisor", right},
              {"quotient", left / right},
              {"remainder", left % right}},
             {{expr.opRange.start(), report.local("integer division", "整数の除算")}},
             expr.sourceRange.end()});
    }

    // Drop the noise of a scaled time literal, such as 0.051000000000000004.
    static double readable(double value) {
        char text[32];
        std::snprintf(text, sizeof text, "%.12g", value);
        return std::strtod(text, nullptr);
    }

    // IEEE 1800-2023 3.14.1. A delay is rounded to the precision of its own
    // design element, even if another element uses a finer one.
    void precision(const DelayControl &delay) {
        auto scale = scope.getTimeScale();
        auto &expr = delay.expr.unwrapImplicitConversions();
        if (!scale || !expr.type->isFloating())
            return;
        auto value = constantReal(expr, scope);
        if (!value || !std::isfinite(*value) || *value <= 0)
            return;
        const double ticks = std::pow(1000.0, int(scale->precision.unit) - int(scale->base.unit)) *
                             int(scale->base.magnitude) / int(scale->precision.magnitude);
        const double exact = *value * ticks, rounded = std::round(exact);
        const double error = std::abs(exact - rounded);
        const bool literal = expr.kind == ExpressionKind::RealLiteral ||
                             expr.kind == ExpressionKind::TimeLiteral;
        // A quotient such as 1000.0 / 300 never fits. Ignore a small remainder.
        if (error <= 1e-6 * std::max(1.0, exact) || (!literal && error < 0.01 * exact))
            return;
        result.push_back(
            {"KL-TB-037",
             expr.sourceRange.start(),
             report.local("This delay is finer than the time precision here and is rounded. "
                          "Check the timescale or the delay.",
                          "この遅延はここでの時間精度より細かいため、丸められます。"
                          "時間精度または遅延の値を確認してください。"),
             {{"requested", readable(*value)},
              {"applied", readable(rounded / ticks)},
              {"unit", scale->base.toString()},
              {"precision", scale->precision.toString()}},
             {{delay.sourceRange.start(), report.local("delay control", "遅延制御")}},
             expr.sourceRange.end()});
    }

    void handle(const DelayControl &delay) {
        if (report.opts.enabled("KL-TB-036")) {
            Divisions divisions(*this);
            delay.expr.visit(divisions);
        }
        if (report.opts.enabled("KL-TB-037"))
            precision(delay);
    }
};
} // namespace

AdviceList inspectDelayValues(const Statement &process, const Scope &scope, const Report &report) {
    AdviceList result;
    Delays delays(scope, report, result);
    process.visit(delays);
    return result;
}

namespace {
// IEEE 1800-2023 14.10 and 14.13. A clocking block updates its samples before it
// triggers its own event in the Observed region. A process that waits for the
// raw clock edge races with that update and may read the previous sample.
struct ClockReads {
    const Report &report;
    AdviceList &result;
    using Wait = const SignalEventControl *;
    std::set<std::pair<Wait, const Symbol *>> reported;

    // Follow an interface port to the signal that the parent connects.
    static const Symbol *source(const Expression &expr) {
        auto symbol = expr.unwrapImplicitConversions().getSymbolReference();
        for (int depth = 0; symbol && depth < 8; ++depth) {
            auto scope = symbol->getParentScope();
            auto body = scope ? scope->asSymbol().as_if<InstanceBodySymbol>() : nullptr;
            if (!body || !body->parentInstance)
                return symbol;
            const Symbol *next = nullptr;
            for (auto conn : body->parentInstance->getPortConnections()) {
                auto port = conn->port.as_if<PortSymbol>();
                if (!port || port->internalSymbol != symbol)
                    continue;
                if (auto actual = conn->getExpression())
                    next = actual->unwrapImplicitConversions().getSymbolReference();
            }
            if (!next || next == symbol)
                return symbol;
            symbol = next;
        }
        return symbol;
    }

    struct Reads : ASTVisitor<Reads, VisitFlags::Expressions> {
        ClockReads &owner;
        Wait wait;
        Reads(ClockReads &owner, Wait wait) : owner(owner), wait(wait) {}
        void handle(const AssignmentExpression &expr) { expr.right().visit(*this); }
        void handle(const NamedValueExpression &expr) { owner.read(expr, expr.symbol, wait); }
        void handle(const HierarchicalValueExpression &expr) {
            owner.read(expr, expr.symbol, wait);
        }
        void handle(const MemberAccessExpression &expr) {
            owner.read(expr, expr.member, wait);
            visitDefault(expr);
        }
    };

    void read(const Expression &expr, const Symbol &symbol, Wait wait) {
        auto var = symbol.as_if<ClockVarSymbol>();
        if (!var || var->direction == ArgumentDirection::Out || !var->getParentScope())
            return;
        auto block = var->getParentScope()->asSymbol().as_if<ClockingBlockSymbol>();
        auto event = block ? block->getEvent().as_if<SignalEventControl>() : nullptr;
        if (!event || event->edge != wait->edge || event->iffCondition || wait->iffCondition)
            return;
        auto clock = source(wait->expr);
        if (!clock || clock != source(event->expr) || !reported.emplace(wait, block).second)
            return;
        result.push_back(
            {"KL-TB-040",
             expr.sourceRange.start(),
             report.local("After waiting for the raw clock edge, this clocking variable can still "
                          "hold the previous sample. Wait for the clocking block event.",
                          "クロックのエッジを直接待った直後は、クロッキング変数が 1 つ前の"
                          "サンプル値のことがあります。クロッキングブロックのイベントを待ってくださ"
                          "い。"),
             {{"clocking", block->name},
              {"signal", var->name},
              {"event", std::string(toString(wait->edge) == "PosEdge"   ? "posedge "
                                    : toString(wait->edge) == "NegEdge" ? "negedge "
                                                                        : "") +
                            std::string(clock->name)}},
             {{wait->sourceRange.start(), report.local("raw clock event", "直接待ったエッジ")},
              {block->location, report.local("clocking block", "クロッキングブロック")}},
             expr.sourceRange.end()});
    }

    void check(const Expression &expr, Wait wait) {
        if (!wait)
            return;
        Reads reads(*this, wait);
        expr.visit(reads);
    }

    static Wait join(Wait a, Wait b) { return a == b ? a : nullptr; }

    // Return the raw event that the process waited for last, if no other
    // statement can have moved it to a later region or time.
    Wait scan(const Statement &stmt, Wait wait) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                wait = scan(*item, wait);
            return wait;
        }
        if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return scan(block->body, wait);
            if (auto list = block->body.as_if<StatementList>())
                for (auto item : list->list)
                    scan(*item, wait);
            else
                scan(block->body, wait);
            return block->blockKind == StatementBlockKind::JoinNone ? wait : nullptr;
        }
        if (auto timed = stmt.as_if<TimedStatement>())
            return scan(timed->stmt, timed->timing.as_if<SignalEventControl>());
        if (auto line = stmt.as_if<ExpressionStatement>()) {
            check(line->expr, wait);
            auto assign = line->expr.as_if<AssignmentExpression>();
            auto call = line->expr.as_if<CallExpression>();
            const bool waits = (assign && assign->isBlocking() && assign->timingControl) ||
                               (call && !call->isSystemCall() &&
                                call->getSubroutineKind() == SubroutineKind::Task);
            return waits ? nullptr : wait;
        }
        if (auto decl = stmt.as_if<VariableDeclStatement>()) {
            auto init = decl->symbol.getInitializer();
            if (init && decl->symbol.lifetime == VariableLifetime::Automatic)
                check(*init, wait);
            return wait;
        }
        if (auto cond = stmt.as_if<ConditionalStatement>()) {
            for (auto &item : cond->conditions)
                check(*item.expr, wait);
            auto taken = scan(cond->ifTrue, wait);
            return join(taken, cond->ifFalse ? scan(*cond->ifFalse, wait) : wait);
        }
        if (auto sel = stmt.as_if<CaseStatement>()) {
            check(sel->expr, wait);
            auto after = wait;
            for (auto &item : sel->items)
                after = join(after, scan(*item.stmt, wait));
            return sel->defaultCase ? join(after, scan(*sel->defaultCase, wait)) : after;
        }
        if (auto loop = stmt.as_if<RepeatLoopStatement>())
            return scan(loop->body, wait);
        if (auto loop = stmt.as_if<ForeverLoopStatement>()) {
            scan(loop->body, wait);
            return nullptr;
        }
        if (auto loop = stmt.as_if<ForLoopStatement>())
            return join(wait, scan(loop->body, wait));
        if (auto loop = stmt.as_if<ForeachLoopStatement>())
            return join(wait, scan(loop->body, wait));
        if (auto loop = stmt.as_if<WhileLoopStatement>()) {
            check(loop->cond, wait);
            auto after = scan(loop->body, wait);
            // The condition runs again after the body.
            check(loop->cond, after);
            return join(wait, after);
        }
        if (auto loop = stmt.as_if<DoWhileLoopStatement>()) {
            auto after = scan(loop->body, wait);
            check(loop->cond, after);
            return after;
        }
        if (auto assertion = stmt.as_if<ImmediateAssertionStatement>()) {
            if (!assertion->isDeferred)
                check(assertion->cond, wait);
            return wait;
        }
        if (auto ret = stmt.as_if<ReturnStatement>()) {
            if (ret->expr)
                check(*ret->expr, wait);
            return nullptr;
        }
        return stmt.kind == StatementKind::Empty || stmt.kind == StatementKind::EventTrigger
                   ? wait
                   : nullptr;
    }
};
} // namespace

AdviceList inspectClockvarReads(const Statement &process, const Report &report) {
    AdviceList result;
    ClockReads{report, result, {}}.scan(process, nullptr);
    return result;
}

namespace {
// The statements that can end an endless loop from the inside.
struct Endless : ASTVisitor<Endless, VisitFlags::Statements> {
    SourceLocation loop;
    bool leaves = false;
    void handle(const BreakStatement &) { leaves = true; }
    void handle(const ReturnStatement &) { leaves = true; }
    void handle(const DisableStatement &) { leaves = true; }
    void handle(const ExpressionStatement &stmt) {
        auto call = stmt.expr.as_if<CallExpression>();
        if (!call || !call->isSystemCall())
            return;
        auto name = call->getSubroutineName();
        leaves |= name == "$finish" || name == "$fatal" || name == "$stop" || name == "$exit";
    }
};

// The forever loop that keeps this branch from completing, if there is one.
SourceLocation endlessLoop(const Statement &stmt, int depth = 0) {
    if (auto list = stmt.as_if<StatementList>()) {
        for (auto item : list->list)
            if (auto site = endlessLoop(*item, depth))
                return site;
    } else if (auto block = stmt.as_if<BlockStatement>()) {
        if (block->blockKind == StatementBlockKind::Sequential)
            return endlessLoop(block->body, depth);
    } else if (auto timed = stmt.as_if<TimedStatement>())
        return endlessLoop(timed->stmt, depth);
    else if (auto loop = stmt.as_if<ForeverLoopStatement>()) {
        Endless body;
        loop->body.visit(body);
        if (!body.leaves)
            return loop->sourceRange.start();
    } else if (auto line = stmt.as_if<ExpressionStatement>(); line && depth < 4) {
        auto call = line->expr.as_if<CallExpression>();
        if (!call || call->isSystemCall() || call->getSubroutineKind() != SubroutineKind::Task)
            return {};
        auto &task = *std::get<const SubroutineSymbol *>(call->subroutine);
        // An override can have a different body.
        if (!task.isVirtual() && !task.flags.has(MethodFlags::DPIImport))
            return endlessLoop(task.getBody(), depth + 1);
    }
    return {};
}

// IEEE 1800-2023 9.6.1. wait fork returns only after every immediate child of
// the calling process has completed. Report it if later statements depend on
// that. As the last statement it can keep a process alive on purpose.
struct WaitForks {
    const Report &report;
    AdviceList &result;
    struct Child {
        SourceLocation fork, loop;
    };
    using Children = std::optional<Child>;

    // Anything that can end a child makes the result of wait fork unknown.
    static bool canEnd(const Statement &stmt) {
        struct Ends : ASTVisitor<Ends, VisitFlags::AllGood> {
            bool found = false;
            void handle(const DisableStatement &) { found = true; }
            void handle(const CallExpression &call) {
                found |= !call.isSystemCall() && call.getSubroutineName() == "kill";
                visitDefault(call);
            }
        } ends;
        stmt.visit(ends);
        return ends.found;
    }

    Children scan(const Statement &stmt, Children child, const Statement *next) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (size_t i = 0; i < list->list.size(); ++i)
                child = scan(*list->list[i], child,
                             i + 1 < list->list.size() ? list->list[i + 1] : next);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return scan(block->body, child, next);
            auto site =
                block->syntax ? block->syntax->sourceRange().start() : block->sourceRange.start();
            auto branch = [&](const Statement &body) {
                scan(body, {}, nullptr);
                if (auto loop = endlessLoop(body);
                    loop && !child && block->blockKind != StatementBlockKind::JoinAll)
                    child = {{site, loop}};
            };
            if (auto list = block->body.as_if<StatementList>())
                for (auto item : list->list)
                    branch(*item);
            else
                branch(block->body);
        } else if (stmt.kind == StatementKind::DisableFork)
            return {};
        else if (stmt.kind == StatementKind::WaitFork) {
            if (child && next)
                result.push_back(
                    {"KL-TB-038",
                     stmt.sourceRange.start(),
                     report.local("wait fork also waits for a child process that loops forever, so "
                                  "it cannot return. Wait for the finite processes separately.",
                                  "wait fork は無限に繰り返す子プロセスの終了も待つため、"
                                  "先に進みません。終了するプロセスだけを別に待ってください。"),
                     {{"loop", "forever"}, {"waits", "all immediate children"}},
                     {{child->fork, report.local("child process", "子プロセスの起動")},
                      {child->loop, report.local("endless loop", "終わらない繰り返し")},
                      {next->sourceRange.start(),
                       report.local("statement not reached", "到達しない文")}},
                     stmt.sourceRange.end()});
            return {};
        } else if (auto timed = stmt.as_if<TimedStatement>())
            return scan(timed->stmt, child, next);
        // Keep a child only if every path through these statements keeps it.
        else if (auto cond = stmt.as_if<ConditionalStatement>()) {
            auto taken = scan(cond->ifTrue, child, next);
            auto other = cond->ifFalse ? scan(*cond->ifFalse, child, next) : child;
            return taken && other ? child : Children();
        } else if (auto loop = stmt.as_if<RepeatLoopStatement>())
            return scan(loop->body, child, &stmt) ? child : Children();
        else if (auto loop = stmt.as_if<ForLoopStatement>())
            return scan(loop->body, child, &stmt) ? child : Children();
        else if (auto loop = stmt.as_if<ForeachLoopStatement>())
            return scan(loop->body, child, &stmt) ? child : Children();
        else if (auto loop = stmt.as_if<ForeverLoopStatement>())
            scan(loop->body, child, &stmt);
        return child;
    }
};
} // namespace

AdviceList inspectWaitFork(const Statement &process, const Report &report) {
    AdviceList result;
    if (!WaitForks::canEnd(process))
        WaitForks{report, result}.scan(process, {}, nullptr);
    return result;
}
} // namespace kl
