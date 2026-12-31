// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "verification.h"
#include <cmath>
#include <limits>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/SpecifySymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Integer delays in one shared time unit avoid ambiguity from time rounding.
std::optional<int64_t> constant(const Expression &expr, const Symbol &scope) {
    EvalContext ctx(scope);
    auto value = expr.eval(ctx);
    if (value.isInteger() && !value.hasUnknown())
        return value.integer().as<int64_t>();
    if (value.isReal()) {
        double n = value.real();
        if (std::isfinite(n) && n >= 0 && n < 0x1p53 && std::trunc(n) == n)
            return int64_t(n);
    }
    return {};
}

const Symbol *bit(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    if (v.kind != ExpressionKind::NamedValue || !v.type->isSimpleBitVector() ||
        v.type->getBitWidth() != 1)
        return nullptr;
    return v.getSymbolReference();
}

using PortMap = std::map<const Symbol *, const VariableSymbol *>;

PortMap inputMap(const InstanceSymbol &instance, const InstanceBodySymbol &child,
                 const InstanceBodySymbol &parent) {
    std::map<std::string_view, const Symbol *> ports;
    for (auto s : child.getPortList()) {
        auto p = s->as_if<PortSymbol>();
        if (p && p->direction == ArgumentDirection::In && p->internalSymbol)
            ports.emplace(p->name, p->internalSymbol);
    }
    PortMap result;
    for (auto conn : instance.getPortConnections()) {
        auto it = ports.find(conn->port.name);
        if (it == ports.end())
            continue;
        auto actual = conn->getExpression();
        auto sym = actual ? bit(*actual) : nullptr;
        if (sym && sym->kind == SymbolKind::Variable && sym->getParentScope() == &parent)
            result.emplace(it->second, &sym->as<VariableSymbol>());
    }
    return result;
}

struct Check {
    const VariableSymbol &data, &clock;
    EdgeKind dataEdge, clockEdge;
    int64_t limit;
    SourceLocation site;
    std::string_view instance;
};

std::vector<Check> checks(const InstanceBodySymbol &body) {
    std::vector<Check> result;
    for (auto &instance : body.membersOfType<InstanceSymbol>()) {
        if (!instance.isModule() || !instance.arrayPath.empty())
            continue;
        auto &child = instance.getCanonicalBody() ? *instance.getCanonicalBody() : instance.body;
        auto scale = child.getTimeScale();
        if (!scale || !body.getTimeScale() || body.getTimeScale()->base != scale->base)
            continue;
        for (auto &spec : child.membersOfType<SpecifyBlockSymbol>()) {
            auto ports = inputMap(instance, child, body);
            for (auto &check : spec.membersOfType<SystemTimingCheckSymbol>()) {
                if (check.timingCheckKind != SystemTimingCheckKind::Setup)
                    continue;
                auto args = check.getArguments();
                if (args.size() != 3 || !args[0].expr || !args[1].expr || !args[2].expr ||
                    args[0].condition || args[1].condition || !args[0].edgeDescriptors.empty() ||
                    !args[1].edgeDescriptors.empty() ||
                    (args[1].edge != EdgeKind::PosEdge && args[1].edge != EdgeKind::NegEdge))
                    continue;
                auto data = ports.find(bit(*args[0].expr)), clock = ports.find(bit(*args[1].expr));
                if (data == ports.end() || clock == ports.end() || data->second == clock->second)
                    continue;
                auto limit = constant(*args[2].expr, check);
                if (limit && *limit > 0)
                    result.push_back({*data->second, *clock->second, args[0].edge, args[1].edge,
                                      *limit, check.location, instance.name});
            }
        }
    }
    return result;
}

// Only one initial block may drive either input. A declaration initializer
// establishes a level before the first blocking assignment.
bool exclusive(const VariableSymbol &signal, const ProceduralBlockSymbol &proc,
               const analysis::AnalysisManager &manager) {
    bool written = false;
    for (auto driver : manager.getDrivers(signal)) {
        if (driver->flags.has(analysis::DriverFlags::Initializer))
            continue;
        if (driver->containingSymbol != &proc)
            return false;
        written = true;
    }
    return written;
}

std::optional<bool> level(const Expression &expr, const Symbol &scope) {
    auto v = constant(expr, scope);
    if (!v || (*v != 0 && *v != 1))
        return {};
    return bool(*v);
}

struct Setup {
    const Check &check;
    const Report &report;
    const ProceduralBlockSymbol &proc;
    AdviceList &result;
    std::optional<bool> data, clock;
    int64_t time = 0, change = 0;
    SourceLocation last;
    // IEEE 1800-2023 31.3. Require an actual data transition and a
    // strictly later active edge. Do not infer an edge from an unknown.
    bool step(const Statement &stmt) {
        if (auto block = stmt.as_if<BlockStatement>())
            return block->blockKind == StatementBlockKind::Sequential && step(block->body);
        if (auto seq = stmt.as_if<StatementList>()) {
            for (auto line : seq->list)
                if (!step(*line))
                    return false;
            return true;
        }
        if (auto timed = stmt.as_if<TimedStatement>()) {
            auto delay = timed->timing.as_if<DelayControl>();
            if (!delay)
                return false;
            auto n = constant(delay->expr, proc);
            if (!n || *n < 0 || *n > std::numeric_limits<int64_t>::max() - time)
                return false;
            time += *n;
            return step(timed->stmt);
        }
        if (stmt.kind == StatementKind::Empty)
            return true;
        auto line = stmt.as_if<ExpressionStatement>();
        auto assign = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
        if (!assign || assign->timingControl || !assign->isBlocking() || assign->isCompound())
            return false;
        auto target = bit(assign->left());
        if (!target)
            return false;
        auto v = level(assign->right(), proc);
        if (!v)
            return false;
        if (target != &check.data && target != &check.clock)
            return true;
        bool isData = target == &check.data;
        auto &old = isData ? data : clock;
        auto previous = old;
        old = v;
        if (!previous || previous == v)
            return true;
        auto edge = *v ? EdgeKind::PosEdge : EdgeKind::NegEdge;
        auto range = assign->left().sourceRange;
        if (isData) {
            if (check.dataEdge == EdgeKind::None || check.dataEdge == edge) {
                change = time;
                last = range.start();
            }
        } else if (edge == check.clockEdge && last && time > change &&
                   time - change < check.limit) {
            result.push_back(
                {"KL-TB-024",
                 range.start(),
                 report.local("This clock edge is closer to the data transition than the specified "
                              "$setup limit. Move the stimulus earlier unless testing a violation.",
                              "データ変化からこのクロックエッジまでの時間が $setup の指定値より"
                              "短くなります。意図的な違反試験でなければ刺激を早めてください。"),
                 {{"instance", check.instance},
                  {"clock", check.clock.name},
                  {"data", check.data.name},
                  {"edge", *v ? "posedge" : "negedge"},
                  {"timeUnit", proc.getParentScope()->getTimeScale()->base.toString()},
                  {"dataTime", change},
                  {"clockTime", time},
                  {"required", check.limit},
                  {"actual", time - change}},
                 {{last, report.local("data transition", "データ変化")},
                  {check.site, report.local("$setup limit", "セットアップ時間の指定")}},
                 range.end()});
        }
        return true;
    }
};
} // namespace

AdviceList inspectVerificationSetup(const InstanceBodySymbol &body, const Report &report,
                                    const analysis::AnalysisManager &manager) {
    AdviceList result;
    for (const auto &check : checks(body)) {
        for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
            if (proc.procedureKind != ProceduralBlockKind::Initial || proc.isFromAssertion ||
                !exclusive(check.clock, proc, manager) || !exclusive(check.data, proc, manager))
                continue;
            Setup trace{check, report, proc, result, {}, {}, 0, 0, {}};
            if (auto init = check.clock.getInitializer())
                trace.clock = level(*init, proc);
            if (auto init = check.data.getInitializer())
                trace.data = level(*init, proc);
            trace.step(proc.getBody());
        }
    }
    return result;
}
} // namespace kl
