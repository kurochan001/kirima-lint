// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <algorithm>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Statement &unwrap(const Statement &statement) {
    if (auto block = statement.as_if<BlockStatement>();
        block && block->blockKind == StatementBlockKind::Sequential)
        return unwrap(block->body);
    if (auto list = statement.as_if<StatementList>(); list && list->list.size() == 1)
        return unwrap(*list->list.front());
    return statement;
}

const AssignmentExpression *directAssignment(const Statement &statement) {
    auto stmt = unwrap(statement).as_if<ExpressionStatement>();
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
};

void inspectTransfers(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                      const analysis::AnalysisManager &manager) {
    std::vector<Transfer> readers;
    std::map<const Symbol *, Transfer> writers;
    // Only unconditional whole-variable transfers. A second statement can
    // introduce ordering or guards that this deliberately small model lacks.
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::Always &&
                                     proc.procedureKind != ProceduralBlockKind::AlwaysFF))
            continue;
        auto timed = unwrap(proc.getBody()).as_if<TimedStatement>();
        if (!timed)
            continue;
        auto event = edgeOf(timed->timing, body);
        auto assign = directAssignment(timed->stmt);
        if (!event || !assign || !ctx.applies(assign->sourceRange.start(), "KL-RTL-012"))
            continue;
        auto &right = assign->right().unwrapImplicitConversions();
        auto src = localSignal(right, body), dest = localSignal(assign->left(), body);
        if (!src || !dest || dest->kind != SymbolKind::Variable || src == dest ||
            src == event->clock || dest == event->clock ||
            right.type->getBitWidth() != assign->left().type->getBitWidth())
            continue;
        auto &var = dest->as<VariableSymbol>();
        auto drivers = manager.getDrivers(var);
        if (drivers.size() != 1 || drivers.front()->containingSymbol != &proc ||
            drivers.front()->path.lsp != &assign->left() ||
            drivers.front()->flags != analysis::DriverFlags::None)
            continue;
        Transfer transfer{*event, src, &var, assign};
        readers.push_back(transfer);
        if (assign->isBlocking())
            writers.emplace(dest, transfer);
    }
    const auto &report = ctx.report;
    for (const auto &read : readers) {
        auto entry = writers.find(read.source);
        if (entry == writers.end())
            continue;
        const auto &write = entry->second;
        if (write.event.clock != read.event.clock || write.event.edge != read.event.edge)
            continue;
        auto site = read.assignment->right().unwrapImplicitConversions().sourceRange;
        auto edge = write.event.edge == EdgeKind::PosEdge ? "posedge" : "negedge";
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
        auto constant = rhs.getConstant();
        if (constant && !constant->bad()) {
            if (!constant->isInteger() || constant->hasUnknown())
                return false;
        } else if (reset || !localSignal(rhs, body) || rhs.getSymbolReference() == sym)
            return false;

        auto drivers = manager.getDrivers(var);
        if (drivers.empty() || std::any_of(drivers.begin(), drivers.end(), [&](const auto *d) {
                return d->containingSymbol != &proc || d->flags != analysis::DriverFlags::None;
            }))
            return false;
        writes.push_back({&var, assign->left().sourceRange});
        return true;
    };
    auto &s = unwrap(statement);
    if (auto list = s.as_if<StatementList>()) {
        for (auto item : list->list)
            if (!append(*item))
                return {};
    } else if (!append(s))
        return {};
    return writes;
}

void inspectReset(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                  const analysis::AnalysisManager &manager, const ProceduralBlockSymbol &proc) {
    if (proc.procedureKind != ProceduralBlockKind::AlwaysFF || proc.isFromAssertion)
        return;
    auto timed = unwrap(proc.getBody()).as_if<TimedStatement>();
    if (!timed)
        return;
    auto events = timed->timing.as_if<EventListControl>();
    auto branch = unwrap(timed->stmt).as_if<ConditionalStatement>();
    if (!events || events->events.size() != 2 || !branch || !branch->ifFalse ||
        branch->conditions.size() != 1 || branch->conditions.front().pattern)
        return;
    auto reset = edgeOf(*events->events[0], body);
    auto clock = edgeOf(*events->events[1], body);
    if (!reset || !clock || reset->clock == clock->clock)
        return;
    auto condition = &branch->conditions.front().expr->unwrapImplicitConversions();
    bool activeLow = false;
    if (auto unary = condition->as_if<UnaryExpression>()) {
        if (unary->op != UnaryOperator::LogicalNot && unary->op != UnaryOperator::BitwiseNot)
            return;
        activeLow = true;
        condition = &unary->operand().unwrapImplicitConversions();
    }
    auto signal = localSignal(*condition, body);
    if (signal == clock->clock)
        std::swap(clock, reset);
    if (signal != reset->clock || activeLow != (reset->edge == EdgeKind::NegEdge))
        return;
    auto cleared = branchWrites(branch->ifTrue, true, body, proc, manager);
    auto normal = branchWrites(*branch->ifFalse, false, body, proc, manager);
    if (!cleared || !normal || cleared->empty() || cleared->size() >= normal->size())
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
    const auto &report = ctx.report;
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
             {{condition->sourceRange.start(), report.local("reset condition", "リセット条件")},
              {reset->site, report.local("asynchronous edge", "非同期エッジ")},
              {write.var->location, report.local("register declaration", "レジスタの宣言")}},
             write.site.end()});
    }
}
} // namespace

AdviceList inspectSequential(const InstanceBodySymbol &body, const Context &ctx,
                             const analysis::AnalysisManager &manager) {
    AdviceList result;
    if (body.getDefinition().definitionKind != DefinitionKind::Module)
        return result;
    if (ctx.report.opts.enabled("KL-RTL-012"))
        inspectTransfers(result, body, ctx, manager);
    if (ctx.report.opts.enabled("KL-RTL-013"))
        for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>())
            inspectReset(result, body, ctx, manager, proc);
    return result;
}
} // namespace kl
