// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "cdc.h"
#include "changes.h"
#include "runtime_checks.h"
#include <algorithm>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const AssignmentExpression *directAssignment(const Statement &statement) {
    auto stmt = sequenceBody(statement).as_if<ExpressionStatement>();
    auto expr = stmt ? stmt->expr.as_if<AssignmentExpression>() : nullptr;
    if (!expr || expr->isCompound() || expr->timingControl || expr->isLValueArg() ||
        expr->left().kind != ExpressionKind::NamedValue)
        return nullptr;
    return expr;
}

const Symbol *localSignal(const Expression &expr, const InstanceBodySymbol &body) {
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isSimpleBitVector())
        return nullptr;
    auto sym = expr.getSymbolReference();
    if (!sym || sym->getParentScope() != &body ||
        (sym->kind != SymbolKind::Variable && sym->kind != SymbolKind::Net))
        return nullptr;
    return sym;
}

struct Trigger {
    EdgeKind edge;
    const Symbol *clock;
    SourceLocation site;
};

std::optional<Trigger> edgeOf(const TimingControl &timing, const InstanceBodySymbol &body) {
    auto event = timing.as_if<SignalEventControl>();
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    auto &expr = event->expr.unwrapImplicitConversions();
    auto clock = localSignal(expr, body);
    if (!clock || expr.type->getBitWidth() != 1)
        return {};
    return Trigger{event->edge, clock, expr.sourceRange.start()};
}

struct Transfer {
    Trigger event;
    const Symbol *source;
    const VariableSymbol *dest;
    const AssignmentExpression *assignment;
    bool hasReset;
    bool alone; // the only statement in its process
};

const char *edgeName(EdgeKind edge) { return edge == EdgeKind::PosEdge ? "posedge" : "negedge"; }

// A fill literal such as '0 may not have a folded value on its own node.
// Read the value before conversion so a two-state target cannot hide X/Z.
// Parameters and enumerators have no folded value either, so evaluate them.
std::optional<bool> constantTruth(const Expression &expr, const InstanceBodySymbol &body) {
    auto &value = expr.unwrapImplicitConversions();
    if (auto fill = value.as_if<UnbasedUnsizedIntegerLiteral>()) {
        auto bit = fill->getLiteralValue();
        if (bit.isUnknown())
            return {};
        return bool(bit);
    }
    EvalContext ctx(body);
    auto constant = value.eval(ctx);
    if (!constant.isInteger() || constant.hasUnknown())
        return {};
    return constant.isTrue();
}

// Recognize the control signal by its resolved symbol, never by a suffix
// such as "_n". Ignore compound guards and unknown or wider comparison values.
struct ResetGuard {
    const Symbol *signal;
    SourceLocation site;
    bool activeLow;
};

std::optional<ResetGuard> resetGuard(const ConditionalStatement &branch,
                                     const InstanceBodySymbol &body) {
    if (branch.conditions.size() != 1 || branch.conditions.front().pattern)
        return {};
    auto condition = &branch.conditions.front().expr->unwrapImplicitConversions();
    bool activeLow = false;
    if (auto unary = condition->as_if<UnaryExpression>()) {
        if (unary->op != UnaryOperator::LogicalNot && unary->op != UnaryOperator::BitwiseNot)
            return {};
        activeLow = true;
        condition = &unary->operand().unwrapImplicitConversions();
    } else if (auto cmp = condition->as_if<BinaryExpression>()) {
        if (cmp->op != BinaryOperator::Equality && cmp->op != BinaryOperator::Inequality)
            return {};
        auto value = &cmp->right();
        condition = &cmp->left();
        if (!localSignal(condition->unwrapImplicitConversions(), body))
            std::swap(condition, value);
        auto bit = constantTruth(*value, body);
        if (!bit || value->type->getBitWidth() != 1)
            return {};
        activeLow = cmp->op == BinaryOperator::Equality ? !*bit : *bit;
        condition = &condition->unwrapImplicitConversions();
    }
    auto signal = localSignal(*condition, body);
    if (!signal || condition->type->getBitWidth() != 1)
        return {};
    return ResetGuard{signal, condition->sourceRange.start(), activeLow};
}

} // namespace

// Follow at most one continuous driver. A variable initializer is a one-time
// assignment, unlike a net declaration assignment.
const Expression *continuousDriver(const Symbol &signal, const analysis::AnalysisManager &manager) {
    auto drivers = manager.getDrivers(signal.as<ValueSymbol>());
    if (auto net = signal.as_if<NetSymbol>()) {
        if (net->getDelay())
            return nullptr;
        if (auto init = net->getInitializer()) {
            if (drivers.empty() || (drivers.size() == 1 &&
                                    drivers.front()->flags == analysis::DriverFlags::Initializer))
                return init;
            return nullptr;
        }
    }
    if (drivers.size() != 1 || drivers.front()->flags != analysis::DriverFlags::None)
        return nullptr;
    auto driver = drivers.front()->containingSymbol->as_if<ContinuousAssignSymbol>();
    if (!driver || driver->getDelay())
        return nullptr;
    auto assign = driver->getAssignment().as_if<AssignmentExpression>();
    if (!assign || assign->left().kind != ExpressionKind::NamedValue ||
        assign->left().getSymbolReference() != &signal)
        return nullptr;
    return &assign->right();
}

namespace {
struct ClockedUpdate {
    const SignalEventControl &event;
    const Statement &data;
    const Statement *reset;
    std::optional<ResetGuard> guard;
};

// With two events, require a matching reset guard to distinguish the clock
// from the other edge. Do not infer clocks from the order of the event list.
std::optional<ClockedUpdate> clockedUpdate(const ProceduralBlockSymbol &proc,
                                           const InstanceBodySymbol &body) {
    if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::AlwaysFF &&
                                 proc.procedureKind != ProceduralBlockKind::Always))
        return {};
    auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
    if (!timed)
        return {};
    auto event = timed->timing.as_if<SignalEventControl>();
    auto update = &timed->stmt;
    const Statement *reset = nullptr;
    std::optional<ResetGuard> guard;
    if (auto events = timed->timing.as_if<EventListControl>()) {
        auto branch = sequenceBody(timed->stmt).as_if<ConditionalStatement>();
        if (events->events.size() != 2 || !branch || !branch->ifFalse)
            return {};
        guard = resetGuard(*branch, body);
        if (!guard)
            return {};
        for (size_t i = 0; i < 2; ++i) {
            auto trigger = edgeOf(*events->events[i], body);
            if (trigger && trigger->clock == guard->signal &&
                (trigger->edge == EdgeKind::NegEdge) == guard->activeLow) {
                event = events->events[1 - i]->as_if<SignalEventControl>();
                if (event &&
                    localSignal(event->expr.unwrapImplicitConversions(), body) == guard->signal)
                    return {};
            }
        }
        update = branch->ifFalse;
        reset = &branch->ifTrue;
    }
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    return ClockedUpdate{*event, *update, reset, guard};
}

void inspectClockLogic(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                       const analysis::AnalysisManager &manager,
                       const ProceduralBlockSymbol &proc) {
    auto update = clockedUpdate(proc, body);
    if (!update)
        return;
    if (proc.procedureKind == ProceduralBlockKind::Always) {
        auto assign = directAssignment(update->data);
        if (!assign || !assign->isNonBlocking())
            return;
    }

    auto &edge = update->event.expr.unwrapImplicitConversions();
    if (!edge.type->isSimpleBitVector() || edge.type->getBitWidth() != 1)
        return;
    auto signal = localSignal(edge, body);
    auto driver = signal ? continuousDriver(*signal, manager) : &edge;
    if (!driver || !ctx.matchesRole(driver->sourceRange.start(), "rtl"))
        return;
    auto &logic = driver->unwrapImplicitConversions();
    std::string_view op;
    SourceLocation opSite;
    std::vector<const Expression *> operands;
    if (auto binary = logic.as_if<BinaryExpression>()) {
        if (!OpInfo::isBitwise(binary->op) && binary->op != BinaryOperator::LogicalAnd &&
            binary->op != BinaryOperator::LogicalOr)
            return;
        op = OpInfo::getText(binary->op);
        opSite = binary->opRange.start();
        operands = {&binary->left(), &binary->right()};
    } else if (auto mux = logic.as_if<ConditionalExpression>()) {
        if (mux->conditions.size() != 1 || mux->conditions.front().pattern)
            return;
        op = "?:";
        opSite = mux->opLoc;
        operands = {&*mux->conditions.front().expr, &mux->left(), &mux->right()};
    } else
        return;

    const auto &report = ctx.report;
    Advice item{"KL-RTL-015",
                edge.sourceRange.start(),
                report.local(
                    "Combinational logic drives this clock edge. Check whether changing an "
                    "input can create an extra edge. Consider an enable or a dedicated clock cell.",
                    "組み合わせ論理の出力でクロックエッジを検出します。入力の変化で余分な"
                    "エッジが生じないか確認し、イネーブルや専用セルの利用を検討してください。"),
                {{"edge", edgeName(update->event.edge)}, {"operator", op}},
                {{opSite, report.local("clock logic", "クロックの生成箇所")}},
                edge.sourceRange.end()};
    if (signal)
        item.evidence["clock"] = signal->name;
    std::set<const Symbol *> inputs;
    for (auto operand : operands) {
        auto &expr = operand->unwrapImplicitConversions();
        auto input = localSignal(expr, body);
        if (!input || expr.type->getBitWidth() != 1 || input == signal ||
            !inputs.insert(input).second)
            return;
        item.evidence["inputs"].push_back(input->name);
        item.related.emplace_back(input->location, report.local("logic input", "論理入力の宣言"));
    }
    result.push_back(std::move(item));
}

// Find the nonblocking assignments to whole variables that run every time the
// block does. Other statements may do anything except write the same variable,
// wait or leave the block.
std::vector<const AssignmentExpression *> steadyWrites(const Statement &statement) {
    std::vector<const AssignmentExpression *> result;
    auto &block = sequenceBody(statement);
    if (auto assign = directAssignment(block))
        return {assign};
    auto list = block.as_if<StatementList>();
    if (!list)
        return result;
    std::map<const Symbol *, size_t> writers;
    for (auto stmt : list->list) {
        Changes changes;
        stmt->visit(changes);
        if (changes.suspends || changes.leaves)
            return {};
        for (auto symbol : changes.written)
            ++writers[symbol];
        auto assign = directAssignment(*stmt);
        if (assign && assign->isNonBlocking())
            result.push_back(assign);
    }
    std::erase_if(result,
                  [&](auto item) { return writers[item->left().getSymbolReference()] != 1; });
    return result;
}

void inspectTransfers(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                      const analysis::AnalysisManager &manager) {
    std::vector<Transfer> readers;
    std::map<const Symbol *, Transfer> writers;
    // Only whole-variable transfers, optionally with a constant async reset.
    using Assignments = std::vector<const AssignmentExpression *>;
    auto collect = [&](const ProceduralBlockSymbol &proc, const Trigger &event,
                       const AssignmentExpression &assign, const Assignments *clears, bool alone) {
        if (!ctx.matchesRole(assign.sourceRange.start(), "rtl"))
            return;
        auto &right = assign.right().unwrapImplicitConversions();
        auto src = localSignal(right, body), dest = localSignal(assign.left(), body);
        if (!src || !dest || dest->kind != SymbolKind::Variable || src == dest ||
            src == event.clock || dest == event.clock ||
            right.type->getBitWidth() != assign.left().type->getBitWidth())
            return;
        auto &var = dest->as<VariableSymbol>();
        auto drivers = manager.getDrivers(var);
        if (drivers.empty() || std::any_of(drivers.begin(), drivers.end(), [&](const auto *d) {
                return d->containingSymbol != &proc || d->flags != analysis::DriverFlags::None;
            }))
            return;
        if (clears) {
            auto clear = std::find_if(clears->begin(), clears->end(), [&](auto item) {
                return item->left().getSymbolReference() == dest;
            });
            if (clear == clears->end() || !(*clear)->isNonBlocking() || !assign.isNonBlocking() ||
                !constantTruth((*clear)->right(), body).has_value())
                return;
        } else if (alone && (drivers.size() != 1 || drivers.front()->path.lsp != &assign.left()))
            return;
        Transfer transfer{event, src, &var, &assign, clears != nullptr, alone};
        readers.push_back(transfer);
        writers.emplace(dest, transfer);
    };
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        auto update = clockedUpdate(proc, body);
        if (!update || (update->reset && !ctx.report.opts.enabled("KL-RTL-017")))
            continue;
        auto event = edgeOf(update->event, body);
        if (!event)
            continue;
        Assignments clears;
        if (update->reset)
            clears = steadyWrites(*update->reset);
        auto reset = update->reset ? &clears : nullptr;
        if (auto assign = directAssignment(update->data))
            collect(proc, *event, *assign, reset, true);
        else if (ctx.report.opts.enabled("KL-RTL-017"))
            for (auto item : steadyWrites(update->data))
                collect(proc, *event, *item, reset, false);
    }
    const auto &report = ctx.report;
    for (const auto &read : readers) {
        auto entry = writers.find(read.source);
        if (entry == writers.end())
            continue;
        const auto &write = entry->second;
        auto site = read.assignment->right().unwrapImplicitConversions().sourceRange;
        if (write.event.clock != read.event.clock) {
            const auto width = read.assignment->left().type->getBitWidth();
            if (!report.opts.enabled("KL-RTL-017") || width < 2 ||
                !write.assignment->isNonBlocking() || !read.assignment->isNonBlocking())
                continue;
            result.push_back(
                {"KL-RTL-017",
                 site.start(),
                 report.local("Possible multi-bit CDC. A register directly samples a bus written "
                              "under a different clock signal. Check the clock relationship and "
                              "how the receiver gets a coherent word.",
                              "マルチビット CDC の候補です。別のクロック信号で更新したバスを"
                              "直接取り込んでいます。クロックの関係と、全ビットを一緒に"
                              "受け取れる条件を確認してください。"),
                 {{"signal", read.source->name},
                  {"width", width},
                  {"writerClock", write.event.clock->name},
                  {"writerEdge", edgeName(write.event.edge)},
                  {"readerClock", read.event.clock->name},
                  {"readerEdge", edgeName(read.event.edge)},
                  {"readerTarget", read.dest->name}},
                 {{write.assignment->left().sourceRange.start(),
                   report.local("bus update", "バスの更新")},
                  {write.event.site, report.local("writer clock", "書き手のクロック")},
                  {read.event.site, report.local("reader clock", "読み手のクロック")}},
                 site.end()});
            continue;
        }
        if (!report.opts.enabled("KL-RTL-012") || read.hasReset || !read.alone || !write.alone ||
            !write.assignment->isBlocking() || write.event.edge != read.event.edge)
            continue;
        auto edge = edgeName(write.event.edge);
        result.push_back(
            {"KL-RTL-012",
             site.start(),
             report.local("A separate process writes this signal with a blocking assignment on the "
                          "same clock edge. Check whether the reader must see the previous value.",
                          "同じクロックエッジで別プロセスがこの信号にブロッキング代入します。"
                          "読み手が更新前の値を必要とするか確認してください。"),
             {{"clock", read.event.clock->name},
              {"edge", edge},
              {"signal", read.source->name},
              {"writerInput", write.source->name},
              {"readerTarget", read.dest->name},
              {"writerAssignment", "="},
              {"readerAssignment", read.assignment->isBlocking() ? "=" : "<="}},
             {{write.assignment->left().sourceRange.start(),
               report.local("blocking write", "ブロッキング代入")},
              {write.event.site, report.local("writer clock", "書き手のクロック")},
              {read.event.site, report.local("reader clock", "読み手のクロック")},
              {read.source->location, report.local("shared variable", "共有変数の宣言")}},
             site.end()});
    }
}

struct Write {
    const VariableSymbol *var;
    SourceRange site;
    bool data;
};

// Reject the entire branch if any statement can affect control flow, write
// indirectly or update only a selection. No inference through nested guards.
std::optional<std::vector<Write>> branchWrites(const Statement &statement, bool reset,
                                               const InstanceBodySymbol &body,
                                               const ProceduralBlockSymbol &proc,
                                               const analysis::AnalysisManager &manager) {
    std::vector<Write> writes;
    std::set<const VariableSymbol *> seen;
    auto append = [&](const Statement &s) {
        auto assign = directAssignment(s);
        if (!assign || !assign->isNonBlocking())
            return false;
        auto sym = localSignal(assign->left(), body);
        if (!sym || sym->kind != SymbolKind::Variable)
            return false;
        auto &var = sym->as<VariableSymbol>();
        if (var.getInitializer() || !seen.insert(&var).second)
            return false;
        auto &rhs = assign->right().unwrapImplicitConversions();
        bool data = !constantTruth(rhs, body).has_value();
        if (data && (reset || !localSignal(rhs, body) || rhs.getSymbolReference() == sym))
            return false;

        auto drivers = manager.getDrivers(var);
        if (drivers.empty() || std::any_of(drivers.begin(), drivers.end(), [&](const auto *d) {
                return d->containingSymbol != &proc || d->flags != analysis::DriverFlags::None;
            }))
            return false;
        writes.push_back({&var, assign->left().sourceRange, data});
        return true;
    };
    auto &s = sequenceBody(statement);
    if (auto list = s.as_if<StatementList>()) {
        for (auto item : list->list)
            if (!append(*item))
                return {};
    } else if (!append(s))
        return {};
    return writes;
}

// A synchronizer is often written as several assignments in a single block.
// Keep the wider collection separate from the single-transfer rules 012/017.
void collectClockedWrites(ClockedWrites &writes, const InstanceBodySymbol &body, const Context &ctx,
                          const analysis::AnalysisManager &manager,
                          const ProceduralBlockSymbol &proc) {
    auto update = clockedUpdate(proc, body);
    if (!update)
        return;
    auto event = edgeOf(update->event, body);
    if (!event || !ctx.matchesRole(event->site, "rtl"))
        return;
    if (update->reset && !branchWrites(*update->reset, true, body, proc, manager))
        return;

    ClockedWrites pending;
    auto collect = [&](const Statement &stmt) {
        auto assign = directAssignment(stmt);
        if (!assign || !assign->isNonBlocking() ||
            !ctx.matchesRole(assign->sourceRange.start(), "rtl"))
            return false;
        auto dest = localSignal(assign->left(), body);
        if (!dest || dest == event->clock || dest->kind != SymbolKind::Variable)
            return false;
        auto &var = dest->as<VariableSymbol>();
        auto drivers = manager.getDrivers(var);
        if (var.getInitializer() || drivers.empty() ||
            std::any_of(drivers.begin(), drivers.end(), [&](const auto *d) {
                return d->containingSymbol != &proc || d->flags != analysis::DriverFlags::None;
            }))
            return false;
        return pending.emplace(dest, ClockedWrite{event->clock, edgeName(event->edge), assign})
            .second;
    };
    const auto &data = sequenceBody(update->data);
    if (auto list = data.as_if<StatementList>()) {
        for (auto stmt : list->list)
            if (!collect(*stmt))
                return;
    } else if (!collect(data))
        return;
    writes.merge(pending);
}

void inspectUpdates(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                    const ProceduralBlockSymbol &proc) {
    auto update = clockedUpdate(proc, body);
    if (!update)
        return;
    auto event = edgeOf(update->event, body);
    if (!event || !ctx.matchesRole(event->site, "rtl"))
        return;
    const auto &report = ctx.report;
    if (report.opts.enabled("KL-RTL-025")) {
        auto list = sequenceBody(update->data).as_if<StatementList>();
        std::map<const Symbol *, SourceRange> previous;
        if (list) {
            for (auto stmt : list->list) {
                auto assign = directAssignment(*stmt);
                auto dest = assign ? localSignal(assign->left(), body) : nullptr;
                // A branch or delay ends the run of unconditional writes.
                if (!dest || dest->kind != SymbolKind::Variable || !assign->isNonBlocking() ||
                    !ctx.matchesRole(assign->sourceRange.start(), "rtl")) {
                    previous.clear();
                    continue;
                }
                auto site = assign->left().sourceRange;
                if (auto it = previous.find(dest); it != previous.end()) {
                    result.push_back(
                        {"KL-RTL-025",
                         it->second.start(),
                         report.local("A later nonblocking assignment to this entire register "
                                      "overwrites this update in the same clocked block. Check the "
                                      "intended priority.",
                                      "同じブロック内で、この後にもう一度レジスタ全体に"
                                      "ノンブロッキング代入しています。後の値が残るため、"
                                      "代入の優先順位を確認してください。"),
                         {{"register", dest->name}, {"clock", event->clock->name}},
                         {{site.start(), report.local("later write", "後続の代入")},
                          {event->site, report.local("clock", "クロック")}},
                         it->second.end()});
                }
                previous.insert_or_assign(dest, site);
            }
        }
    }
    if (!update->reset || !report.opts.enabled("KL-RTL-026"))
        return;
    auto clear = directAssignment(*update->reset);
    auto normal = directAssignment(update->data);
    if (!clear || !normal || !clear->isNonBlocking() || !normal->isNonBlocking() ||
        !ctx.matchesRole(normal->sourceRange.start(), "rtl"))
        return;
    auto dest = localSignal(clear->left(), body);
    auto &load = clear->right().unwrapImplicitConversions();
    auto incoming = localSignal(load, body);
    auto data = localSignal(normal->right().unwrapImplicitConversions(), body);
    if (!dest || dest->kind != SymbolKind::Variable || dest != localSignal(normal->left(), body) ||
        !incoming || !data || data == incoming || data == dest || incoming == dest ||
        incoming == event->clock)
        return;
    auto &guard = update->guard;
    if (!guard || incoming == guard->signal)
        return;
    result.push_back(
        {"KL-RTL-026",
         load.sourceRange.start(),
         report.local("The asynchronous branch loads a signal into this register. "
                      "Check whether asynchronous data loading or a fixed reset value is intended.",
                      "非同期分岐で信号の値をレジスタに取り込んでいます。非同期ロードを意図したか、"
                      "固定のリセット値が必要か確認してください。"),
         {{"register", dest->name},
          {"clock", event->clock->name},
          {"control", guard->signal->name},
          {"asyncInput", incoming->name},
          {"dataInput", data->name}},
         {{guard->site, report.local("asynchronous control", "非同期制御")},
          {normal->left().sourceRange.start(), report.local("normal write", "通常時の代入")}},
         load.sourceRange.end()});
}

void inspectReset(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                  const analysis::AnalysisManager &manager, const ProceduralBlockSymbol &proc) {
    const bool ff = proc.procedureKind == ProceduralBlockKind::AlwaysFF;
    if (proc.isFromAssertion || (!ff && proc.procedureKind != ProceduralBlockKind::Always))
        return;
    auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
    if (!timed)
        return;
    auto events = timed->timing.as_if<EventListControl>();
    auto branch = sequenceBody(timed->stmt).as_if<ConditionalStatement>();
    if (!events || events->events.size() != 2 || !branch || !branch->ifFalse)
        return;
    auto reset = edgeOf(*events->events[0], body);
    auto clock = edgeOf(*events->events[1], body);
    if (!reset || !clock || reset->clock == clock->clock)
        return;
    auto guard = resetGuard(*branch, body);
    if (!guard)
        return;
    const auto &[signal, site, activeLow] = *guard;
    if (signal == clock->clock)
        std::swap(clock, reset);
    if (signal != reset->clock)
        return;
    const auto &report = ctx.report;
    const bool mismatch = activeLow != (reset->edge == EdgeKind::NegEdge);
    // Preserve the original scope of the partial-reset experiment.
    if (!mismatch && (!ff || branch->conditions.front().expr->unwrapImplicitConversions().kind ==
                                 ExpressionKind::BinaryOp))
        return;
    if (!report.opts.enabled(mismatch ? "KL-RTL-016" : "KL-RTL-013"))
        return;
    auto cleared = branchWrites(branch->ifTrue, true, body, proc, manager);
    auto normal = branchWrites(*branch->ifFalse, false, body, proc, manager);
    if (!cleared || !normal || cleared->empty() || cleared->size() > normal->size())
        return;

    std::set<const Symbol *> targets;
    for (const auto &write : *normal)
        targets.insert(write.var);
    Strings assigned;
    for (const auto &write : *cleared) {
        if (!targets.erase(write.var))
            return;
        assigned.emplace_back(write.var->name);
    }
    if (mismatch) {
        // Require an actual data transfer to a register cleared by the guard.
        // Two constant branches alone do not identify the intended reset.
        bool data = false;
        for (const auto &write : *normal)
            if (write.data && !targets.contains(write.var))
                data = true;
        if (!data)
            return;
        result.push_back(
            {"KL-RTL-016",
             reset->site,
             report.local("The asynchronous edge selects the opposite level from the constant "
                          "reset branch for a 0/1 transition. Check the edge and guard polarity.",
                          "0 と 1 の間で変化するとき、非同期エッジの後の値では定数を代入する"
                          "リセット分岐に入りません。エッジと条件の極性を確認してください。"),
             {{"clock", clock->clock->name},
              {"reset", signal->name},
              {"resetEdge", edgeName(reset->edge)},
              {"activeLow", activeLow},
              {"assignedInReset", assigned}},
             {{site, report.local("reset condition", "リセット条件")},
              {clock->site, report.local("clock", "クロック")},
              {signal->location, report.local("reset declaration", "リセットの宣言")}}});
        return;
    }
    for (const auto &write : *normal) {
        if (!targets.contains(write.var))
            continue;
        result.push_back(
            {"KL-RTL-013",
             write.site.start(),
             report.local(
                 "Only some registers have an asynchronous reset assignment. Check whether "
                 "this register is read before the first valid update.",
                 "非同期リセット側で一部のレジスタだけに代入しています。"
                 "このレジスタが最初の有効な更新より前に読まれないか確認してください。"),
             {{"clock", clock->clock->name},
              {"edge", clock->edge == EdgeKind::PosEdge ? "posedge" : "negedge"},
              {"reset", signal->name},
              {"activeLow", activeLow},
              {"variable", write.var->name},
              {"assignedInReset", assigned}},
             {{site, report.local("reset condition", "リセット条件")},
              {reset->site, report.local("asynchronous edge", "非同期エッジ")},
              {write.var->location, report.local("register declaration", "レジスタの宣言")}},
             write.site.end()});
    }
}
} // namespace

std::optional<AsyncReset> asyncReset(const ProceduralBlockSymbol &proc,
                                     const InstanceBodySymbol &body) {
    if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::AlwaysFF &&
                                 proc.procedureKind != ProceduralBlockKind::Always))
        return {};
    auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
    auto events = timed ? timed->timing.as_if<EventListControl>() : nullptr;
    auto branch = timed ? sequenceBody(timed->stmt).as_if<ConditionalStatement>() : nullptr;
    if (!events || events->events.size() != 2 || !branch || !branch->ifFalse)
        return {};
    auto guard = resetGuard(*branch, body);
    if (!guard)
        return {};
    for (auto event : events->events) {
        auto trigger = edgeOf(*event, body);
        if (!trigger)
            return {};
        // A mismatched edge leaves the intended polarity open (KL-RTL-016).
        if (trigger->clock == guard->signal &&
            guard->activeLow == (trigger->edge == EdgeKind::NegEdge))
            return AsyncReset{guard->signal, guard->site, guard->activeLow};
    }
    return {};
}

std::optional<AsyncReset> clockedReset(const ProceduralBlockSymbol &proc,
                                       const InstanceBodySymbol &body) {
    if (auto reset = asyncReset(proc, body))
        return reset;
    if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::AlwaysFF &&
                                 proc.procedureKind != ProceduralBlockKind::Always))
        return {};
    auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
    auto branch = timed ? sequenceBody(timed->stmt).as_if<ConditionalStatement>() : nullptr;
    if (!branch || !branch->ifFalse || !edgeOf(timed->timing, body))
        return {};
    auto guard = resetGuard(*branch, body);
    if (!guard)
        return {};
    std::string name(guard->signal->name);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (name.find("rst") == std::string::npos && name.find("reset") == std::string::npos)
        return {};
    return AsyncReset{guard->signal, guard->site, guard->activeLow};
}

AdviceList inspectSequential(const InstanceBodySymbol &body, const Context &ctx,
                             const analysis::AnalysisManager &manager) {
    AdviceList result;
    if (body.getDefinition().definitionKind != DefinitionKind::Module)
        return result;
    if (ctx.report.opts.enabled("KL-RTL-012") || ctx.report.opts.enabled("KL-RTL-017"))
        inspectTransfers(result, body, ctx, manager);
    bool reset = ctx.report.opts.enabled("KL-RTL-013") || ctx.report.opts.enabled("KL-RTL-016");
    bool clock = ctx.report.opts.enabled("KL-RTL-015");
    const auto &opts = ctx.report.opts;
    bool cdc = opts.enabled("KL-RTL-019") || opts.enabled("KL-RTL-020") ||
               opts.enabled("KL-RTL-021") || opts.enabled("KL-RTL-022") ||
               opts.enabled("KL-RTL-023") || opts.enabled("KL-RTL-024");
    bool updates = opts.enabled("KL-RTL-025") || opts.enabled("KL-RTL-026");
    if (reset || clock || cdc || updates) {
        ClockedWrites writes;
        for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
            if (reset)
                inspectReset(result, body, ctx, manager, proc);
            if (clock)
                inspectClockLogic(result, body, ctx, manager, proc);
            if (updates)
                inspectUpdates(result, body, ctx, proc);
            if (cdc)
                collectClockedWrites(writes, body, ctx, manager, proc);
        }
        if (cdc)
            inspectCdc(result, body, ctx, writes, manager);
    }
    return result;
}
} // namespace kl
