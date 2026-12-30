// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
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
} // namespace

AdviceList inspectSequential(const InstanceBodySymbol &body, const Context &ctx,
                             const analysis::AnalysisManager &manager) {
    AdviceList result;
    if (body.getDefinition().definitionKind != DefinitionKind::Module)
        return result;
    if (ctx.report.opts.enabled("KL-RTL-012"))
        inspectTransfers(result, body, ctx, manager);
    return result;
}
} // namespace kl
