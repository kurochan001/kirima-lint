// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <algorithm>
#include <set>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/DataFlowAnalysis.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/Compilation.h>
#include <slang/diagnostics/AnalysisDiags.h>
#include <slang/diagnostics/DriverDiags.h>

namespace kl {
using namespace slang;
using namespace slang::analysis;
using namespace slang::ast;
namespace {
using Variables = std::set<const Symbol *>;

// Collect the variables a statement can change, including through the
// subroutines it calls. A delay lets another process change them as well.
struct Changes : ASTVisitor<Changes, VisitFlags::AllGood> {
    Variables written;
    std::set<const SubroutineSymbol *> visited;
    bool suspends = false, leaves = false, nested = false;

    void target(const Expression &expr) {
        if (auto symbol = expr.getSymbolReference())
            written.insert(symbol);
        else
            expr.visitSymbolReferences(
                [&](const Expression &, const Symbol &symbol) { written.insert(&symbol); });
    }
    void handle(const AssignmentExpression &expr) {
        suspends |= expr.timingControl != nullptr;
        target(expr.left());
        visitDefault(expr);
    }
    void handle(const UnaryExpression &expr) {
        if (OpInfo::isLValue(expr.op))
            target(expr.operand());
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        if (auto routine = std::get_if<const SubroutineSymbol *>(&call.subroutine)) {
            auto formals = (*routine)->getArguments();
            for (size_t i = 0; i < formals.size(); ++i)
                if (formals[i]->direction == ArgumentDirection::Ref)
                    target(*call.arguments()[i]);
            if (visited.insert(*routine).second) {
                const bool saved = leaves;
                (*routine)->getBody().visit(*this);
                leaves = saved;
            }
        } else if (call.hasOutputArgs()) {
            for (auto arg : call.arguments())
                target(*arg);
        }
        visitDefault(call);
    }
    void handle(const TimedStatement &) { suspends = true; }
    void handle(const WaitStatement &) { suspends = true; }
    void handle(const WaitForkStatement &) { suspends = true; }
    void handle(const WaitOrderStatement &) { suspends = true; }
    template <typename T>
        requires(IsAnyOf<T, ForLoopStatement, ForeachLoopStatement, WhileLoopStatement,
                         DoWhileLoopStatement, RepeatLoopStatement, ForeverLoopStatement>)
    void handle(const T &loop) {
        const bool saved = std::exchange(nested, true);
        visitDefault(loop);
        nested = saved;
    }
    void handle(const BreakStatement &) { leaves |= !nested; }
    void handle(const DisableStatement &) { leaves = true; }
    void handle(const ReturnStatement &) { leaves = true; }
};

// slang unrolls a loop only when its variables are automatic. Verilog code
// usually declares the index in the module or a named block, so the loop is
// assumed to be skippable and every assignment in it looks incomplete. Follow
// the same constant iterations for static variables that only the header
// changes. Anything else keeps slang's result.
struct LoopFlow : DataFlowAnalysis<LoopFlow, DataFlowState> {
    using Base = DataFlowAnalysis<LoopFlow, DataFlowState>;
    using Base::handle;

    LoopFlow(AnalysisContext &context, const Symbol &symbol) : Base(context, symbol, false) {}

    void handle(const ForLoopStatement &loop) {
        std::vector<std::pair<const VariableSymbol *, ConstantValue>> start;
        const auto savedSteps = forLoopSteps;
        if (!constantHeader(loop, start)) {
            visitStmt(loop);
            return;
        }
        for (auto init : loop.initializers)
            visit(*init);

        auto &eval = getEvalContext();
        for (auto &[variable, value] : start)
            eval.createLocal(variable, value);
        const bool savedUnroll = std::exchange(inUnrolledForLoop, true);
        while (loop.stopExpr->eval(eval).isTrue()) {
            visit(loop.body);
            for (auto step : loop.steps) {
                visit(*step);
                step->eval(eval);
            }
        }
        inUnrolledForLoop = savedUnroll;
        forLoopSteps = savedSteps;
        for (auto &[variable, _] : start)
            eval.deleteLocal(variable);
    }

  private:
    // Run the header alone first, so that visiting the body cannot start
    // unless the loop is known to end within slang's own step limit.
    bool constantHeader(const ForLoopStatement &loop,
                        std::vector<std::pair<const VariableSymbol *, ConstantValue>> &start) {
        if (!loop.loopVars.empty() || loop.initializers.empty() || !loop.stopExpr ||
            loop.steps.empty())
            return false;
        auto &eval = getEvalContext();
        Variables indices;
        for (auto init : loop.initializers) {
            auto assign = init->as_if<AssignmentExpression>();
            auto variable =
                assign && !assign->isCompound() && assign->left().kind == ExpressionKind::NamedValue
                    ? assign->left().getSymbolReference()->as_if<VariableSymbol>()
                    : nullptr;
            if (!variable || variable->lifetime != VariableLifetime::Static ||
                eval.findLocal(variable) || !indices.insert(variable).second)
                return false;
            auto value = assign->right().eval(eval);
            if (!value)
                return false;
            start.emplace_back(variable, std::move(value));
        }
        Changes body;
        loop.body.visit(body);
        if (body.suspends || body.leaves ||
            std::any_of(indices.begin(), indices.end(),
                        [&](auto variable) { return body.written.contains(variable); }))
            return false;

        for (auto &[variable, value] : start)
            eval.createLocal(variable, value);
        const uint32_t increment = std::max(forLoopSteps, 1u);
        const auto savedSteps = forLoopSteps;
        bool ends = false;
        while (forLoopSteps <= options.maxLoopAnalysisSteps) {
            auto more = loop.stopExpr->eval(eval);
            if (!more || !more.isTrue()) {
                ends = bool(more);
                break;
            }
            if (!std::all_of(loop.steps.begin(), loop.steps.end(),
                             [&](auto step) { return bool(step->eval(eval)); }))
                break;
            forLoopSteps += increment;
        }
        for (auto &[variable, _] : start)
            eval.deleteLocal(variable);
        if (!ends)
            forLoopSteps = savedSteps;
        return ends;
    }
};

struct StaticLoops : ASTVisitor<StaticLoops, VisitFlags::Statements> {
    bool found = false;
    void handle(const ForLoopStatement &loop) {
        found |= loop.loopVars.empty() && !loop.initializers.empty();
        visitDefault(loop);
    }
};

std::vector<Context::PartialAssignment> partialAssignments(const DefaultDFA &flow,
                                                           AnalysisContext &context,
                                                           const ProceduralBlockSymbol &block) {
    std::vector<Context::PartialAssignment> result;
    auto keep = [&](const Symbol &variable, const Expression &expr) {
        result.push_back({&variable, expr.sourceRange.start()});
    };
    flow.visitPartiallyAssigned(true, keep);
    if (result.empty())
        return result;
    StaticLoops loops;
    block.getBody().visit(loops);
    if (!loops.found)
        return result;
    LoopFlow unrolled(context, block);
    unrolled.run();
    if (!unrolled.bad) {
        result.clear();
        unrolled.visitPartiallyAssigned(true, keep);
    }
    return result;
}

// Collect the declarations that are used anywhere other than in a for loop
// that first assigns them. The rest are plain loop indices: every read follows
// an assignment in the same loop, so a value kept between runs has no effect.
// Use locations to cover all instances of a module.
struct OtherUses : ASTVisitor<OtherUses, VisitFlags::AllCanonical> {
    std::set<SourceLocation> found;
    std::set<const InstanceBodySymbol *> bodies;
    Variables indices;

    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated() && bodies.insert(&body).second)
            visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    template <typename T>
        requires(IsAnyOf<T, PortSymbol, ModportPortSymbol>)
    void handle(const T &port) {
        if (port.internalSymbol)
            found.insert(port.internalSymbol->location);
        if constexpr (std::is_same_v<T, PortSymbol>) {
            if (auto expr = port.getInternalExpr())
                expr->visit(*this);
        } else if (port.explicitConnection)
            port.explicitConnection->visit(*this);
    }
    void handle(const ValueExpressionBase &expr) {
        if (!indices.contains(&expr.symbol))
            found.insert(expr.symbol.location);
    }
    void handle(const BlockStatement &block) {
        // A forked process can outlive the loop and read a later value.
        Variables saved;
        const bool forked = block.blockKind != StatementBlockKind::Sequential;
        if (forked)
            saved.swap(indices);
        visitDefault(block);
        if (forked)
            saved.swap(indices);
    }
    void handle(const ForLoopStatement &loop) {
        const auto saved = indices;
        for (auto init : loop.initializers) {
            auto assign = init->as_if<AssignmentExpression>();
            if (assign && !assign->isCompound() && !assign->timingControl &&
                assign->left().kind == ExpressionKind::NamedValue) {
                assign->right().visit(*this);
                indices.insert(assign->left().getSymbolReference());
            } else
                init->visit(*this);
        }
        if (loop.stopExpr)
            loop.stopExpr->visit(*this);
        for (auto step : loop.steps)
            step->visit(*this);
        loop.body.visit(*this);
        indices = saved;
    }
};
} // namespace

void trackFlow(Context &ctx, AnalysisManager &manager) {
    // Keep slang's normal flow analysis and diagnostics. Inspect its final
    // assignment intervals before they go out of scope. Our manager is single-threaded.
    const bool latches = ctx.report.opts.selects("rtl");
    manager.setCustomDFAProvider([&ctx, latches](AnalysisContext &context, const Symbol &symbol,
                                                 const AnalyzedProcedure *parent) {
        ctx.raw = &context.diagnostics;
        DefaultDFA flow(context, symbol, true);
        flow.run();
        if (flow.bad)
            return AnalyzedProcedure(symbol, parent);
        AnalyzedProcedure result(context, symbol, parent, flow);
        auto block = symbol.as_if<ProceduralBlockSymbol>();
        if (latches && block && block->procedureKind == ProceduralBlockKind::Always &&
            result.getSensitivityList().kind == SensitivityList::Kind::Implicit) {
            auto partial = partialAssignments(flow, context, *block);
            if (!partial.empty())
                ctx.partial[block] = std::move(partial);
        }
        return result;
    });
}

void ignoreLoopIndices(Context &ctx, const RootSymbol &root) {
    if (ctx.partial.empty())
        return;
    OtherUses uses;
    root.visit(uses);
    for (auto &[_, assignments] : ctx.partial)
        std::erase_if(assignments, [&](const auto &item) {
            return !uses.found.contains(item.variable->location);
        });
}

void orderDiagnostics(Context &ctx, const RootSymbol &root) {
    // slang checks conflicting variables and default disable conditions in the
    // order of hash tables keyed by address, then usually keeps one instance for
    // each source location. Fix the order so that every run keeps the same one.
    // Prefer a variable that is assigned directly to one reached through a port.
    // Leave other diagnostics in place, because their order is already stable.
    if (!ctx.raw)
        return;
    std::set<const Symbol *> disables;
    for (auto &[scope, _] : root.getCompilation().getDefaultDisableMap())
        disables.insert(&scope->asSymbol());
    static const std::set<DiagCode> codes = {
        diag::MultipleAlwaysAssigns, diag::MultipleContAssigns,     diag::MixedVarAssigns,
        diag::ForceMixedVarAssigns,  diag::MultipleUWireDrivers,    diag::MultipleUDNTDrivers,
        diag::InputPortAssign,       diag::InputPortCoercion,       diag::OutputPortCoercion,
        diag::ClockVarTargetAssign,  diag::ClockVarTargetProcAssign};
    struct Entry {
        bool viaPort;
        std::string path;
        Diagnostic diag;
    };
    std::vector<size_t> slots;
    std::vector<Entry> entries;
    for (size_t i = 0; i < ctx.raw->size(); ++i) {
        auto &d = (*ctx.raw)[i];
        if (!d.symbol || (!codes.contains(d.code) && !disables.contains(d.symbol)))
            continue;
        const bool viaPort = std::any_of(d.notes.begin(), d.notes.end(), [](const auto &note) {
            return note.code == diag::NotePortConnHere;
        });
        slots.push_back(i);
        entries.push_back({viaPort, d.symbol->getHierarchicalPath(), d});
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return std::tie(a.viaPort, a.path) < std::tie(b.viaPort, b.path);
    });
    for (size_t i = 0; i < slots.size(); ++i)
        (*ctx.raw)[slots[i]] = std::move(entries[i].diag);
}
} // namespace kl
