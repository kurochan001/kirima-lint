// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "cdc.h"
#include "evaluated.h"
#include "handbook.h"
#include "runtime_checks.h"
#include <algorithm>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const SubroutineSymbol *userFunction(const CallExpression &call) {
    auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine);
    if (!method || !*method || (*method)->subroutineKind != SubroutineKind::Function ||
        (*method)->flags.has(MethodFlags::DPIImport))
        return nullptr;
    return *method;
}

struct Reference {
    const ValueSymbol *signal;
    SourceLocation site;
};

// Module signals read by an expression or a statement, in source order. The
// selectors of an assigned element are read, the assigned variable is not.
struct Reads : ModuleVisitor<Reads> {
    using ModuleVisitor::handle;
    std::vector<Reference> signals;
    std::vector<const CallExpression *> calls;
    std::set<const ValueSymbol *> written;

    void target(const Expression &expr) {
        if (auto select = expr.as_if<ElementSelectExpression>()) {
            target(select->value());
            select->selector().visit(*this);
        } else if (auto part = expr.as_if<RangeSelectExpression>()) {
            target(part->value());
            part->left().visit(*this);
            part->right().visit(*this);
        } else if (auto member = expr.as_if<MemberAccessExpression>())
            target(member->value());
        else if (auto join = expr.as_if<ConcatenationExpression>())
            for (auto item : join->operands())
                target(*item);
        else if (auto signal = wholeSignal(expr))
            written.insert(signal);
    }
    void handle(const AssignmentExpression &expr) {
        target(expr.left());
        if (!expr.isLValueArg())
            expr.right().visit(*this);
    }
    void handle(const UnaryExpression &expr) {
        if (OpInfo::isLValue(expr.op))
            target(expr.operand());
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        if (userFunction(call))
            calls.push_back(&call);
        visitEvaluated(call, *this);
    }
    void handle(const NamedValueExpression &expr) {
        auto kind = expr.symbol.kind;
        if ((kind == SymbolKind::Variable || kind == SymbolKind::Net) && inModule(expr.symbol))
            signals.push_back({&expr.symbol, expr.sourceRange.start()});
    }
    bool reads(const ValueSymbol &signal) const {
        return std::any_of(signals.begin(), signals.end(),
                           [&](auto &item) { return item.signal == &signal; });
    }
};

// A table filled by an initial block or a declaration does not change later.
bool changesLater(const ValueSymbol &signal, const analysis::AnalysisManager &manager) {
    for (auto driver : manager.getDrivers(signal))
        if (driver->source != analysis::DriverSource::Initial &&
            !(driver->flags.has(analysis::DriverFlags::Initializer) &&
              signal.kind == SymbolKind::Variable))
            return true;
    return false;
}

struct Functions {
    const analysis::AnalysisManager &manager;
    std::map<const SubroutineSymbol *, std::vector<Reference>> cache;

    // Include the functions called by this one. Mark it first, so that a
    // recursive function ends the search.
    const std::vector<Reference> &reads(const SubroutineSymbol &function) {
        auto [entry, added] = cache.try_emplace(&function);
        if (added) {
            Reads scan;
            function.getBody().visit(scan);
            std::vector<Reference> found;
            for (auto &item : scan.signals)
                if (!scan.written.contains(item.signal) && changesLater(*item.signal, manager))
                    found.push_back(item);
            for (auto call : scan.calls) {
                auto &nested = reads(*userFunction(*call));
                found.insert(found.end(), nested.begin(), nested.end());
            }
            cache[&function] = std::move(found);
        }
        return cache[&function];
    }
};

struct HiddenInputs : ModuleVisitor<HiddenInputs> {
    using ModuleVisitor::handle;
    const Report &report;
    Functions functions;
    AdviceList result;

    HiddenInputs(const Report &report, const analysis::AnalysisManager &manager)
        : report(report), functions{manager, {}} {}

    // One finding covers all calls of the process, since they share its events.
    template <typename T> void inspect(const T &node, std::string_view context) {
        Reads scan;
        node.visit(scan);
        const CallExpression *first = nullptr;
        SourceLocation site;
        Strings names, called;
        auto add = [](Strings &list, std::string_view name) {
            if (std::find(list.begin(), list.end(), name) == list.end())
                list.emplace_back(name);
        };
        for (auto call : scan.calls) {
            auto function = userFunction(*call);
            for (auto &[signal, location] : functions.reads(*function)) {
                if (scan.reads(*signal) || scan.written.contains(signal))
                    continue;
                if (!first) {
                    first = call;
                    site = location;
                }
                add(names, signal->name);
                add(called, function->name);
            }
        }
        if (!first)
            return;
        auto range = invocationRange(*first);
        result.push_back(
            {"KL-RTL-060",
             range.start(),
             report.local("The called function reads a signal that is not an argument. A change "
                          "of that signal alone does not evaluate this call again. Pass the "
                          "signal as an argument.",
                          "呼び出す関数が引数以外の信号を読んでいます。その信号だけが変化しても"
                          "再評価されません。引数として渡してください。"),
             {{"functions", called}, {"signals", names}, {"context", context}},
             {{site, report.local("read inside the function", "関数内での読み出し")}},
             range.end()});
    }

    void handle(const SubroutineSymbol &) {}
    void handle(const ContinuousAssignSymbol &symbol) {
        if (auto assign = symbol.getAssignment().as_if<AssignmentExpression>())
            inspect(assign->right(), "assign");
    }
    void handle(const NetSymbol &net) {
        if (auto init = net.getInitializer())
            inspect(*init, "assign");
    }
    void handle(const ProceduralBlockSymbol &block);
};

// The body of always @*. always_comb also covers the contents of functions.
const TimedStatement *implicitProcess(const ProceduralBlockSymbol &block) {
    if (block.isFromAssertion || block.procedureKind != ProceduralBlockKind::Always)
        return nullptr;
    auto timed = sequenceBody(block.getBody()).as_if<TimedStatement>();
    return timed && timed->timing.kind == TimingControlKind::ImplicitEvent ? timed : nullptr;
}

void HiddenInputs::handle(const ProceduralBlockSymbol &block) {
    if (auto timed = implicitProcess(block))
        inspect(timed->stmt, "always @*");
}

// A port declaration keeps the initial value in the port symbol.
const Expression *initialValue(const ValueSymbol &signal) {
    if (signal.kind != SymbolKind::Variable)
        return nullptr;
    if (auto init = signal.getInitializer())
        return init;
    auto port = signal.getFirstPortBackref();
    return port ? port->port->getInitializer() : nullptr;
}

struct TimeZero : ModuleVisitor<TimeZero> {
    using ModuleVisitor::handle;
    const Report &report;
    const analysis::AnalysisManager &manager;
    AdviceList result;
    TimeZero(const Report &report, const analysis::AnalysisManager &manager)
        : report(report), manager(manager) {}

    // IEEE 1800-2023 6.8. The declaration sets the value before any process
    // starts. An initial block may still change it after the process waits.
    bool settled(const ValueSymbol &signal) const {
        auto init = initialValue(signal);
        if (!init)
            return false;
        EvalContext ctx(signal);
        auto value = init->eval(ctx);
        if (!value.isInteger() || value.hasUnknown())
            return false;
        auto drivers = manager.getDrivers(signal);
        return std::none_of(drivers.begin(), drivers.end(), [](auto driver) {
            return driver->source == analysis::DriverSource::Initial;
        });
    }

    void handle(const SubroutineSymbol &) {}
    void handle(const ProceduralBlockSymbol &block) {
        auto timed = implicitProcess(block);
        if (!timed)
            return;
        Reads scan;
        timed->stmt.visit(scan);
        const ValueSymbol *output = nullptr;
        for (auto signal : scan.written)
            if (inModule(*signal) && signal->getType().isFourState() && !initialValue(*signal) &&
                (!output || signal->location < output->location))
                output = signal;
        Strings inputs;
        const ValueSymbol *first = nullptr;
        for (auto &item : scan.signals) {
            if (scan.written.contains(item.signal))
                continue;
            if (!settled(*item.signal))
                return;
            if (!first)
                first = item.signal;
            if (std::find(inputs.begin(), inputs.end(), item.signal->name) == inputs.end())
                inputs.emplace_back(item.signal->name);
        }
        if (!output || !first)
            return;
        auto range = timed->timing.sourceRange;
        result.push_back(
            {"KL-RTL-061",
             range.start(),
             report.local(
                 "Every signal read here gets its value in the declaration, so nothing "
                 "changes at time 0. The output stays X until an input changes. "
                 "Use always_comb.",
                 "ここで読む信号はすべて宣言時に値が決まるため、時刻 0 に変化が起きません。"
                 "入力が変化するまで出力は X のままです。always_comb を使ってください。"),
             {{"inputs", inputs}, {"output", output->name}},
             {{first->location, report.local("initialized input", "初期値を持つ入力")},
              {output->location, report.local("output without a value", "値が決まらない出力")}},
             range.end()});
    }
};

// Evaluate PREADY while the reset is active. Unknown inputs stay X, so that
// only a known 0 shows that the output is held low.
struct ResetLevel {
    const analysis::AnalysisManager &manager;
    const InstanceBodySymbol &body;
    std::map<const Symbol *, ConstantValue> known;

    ConstantValue value(const Expression &expr, int depth = 0) {
        Reads scan;
        expr.visit(scan);
        EvalContext ctx(body, EvalFlags::IsScript);
        ctx.pushEmptyFrame();
        for (auto &item : scan.signals)
            if (!ctx.findLocal(item.signal))
                ctx.createLocal(item.signal, signal(*item.signal, depth));
        return expr.eval(ctx);
    }
    ConstantValue signal(const ValueSymbol &symbol, int depth) {
        if (auto it = known.find(&symbol); it != known.end())
            return it->second;
        if (depth < 4 && symbol.getType().isIntegral())
            if (auto driver = continuousDriver(symbol, manager))
                if (auto result = value(*driver, depth + 1))
                    return result;
        return symbol.getType().getDefaultValue().isInteger()
                   ? ConstantValue(SVInt::createFillX(symbol.getType().getBitWidth(),
                                                      symbol.getType().isSigned()))
                   : ConstantValue();
    }
};

struct ResetValues : ModuleVisitor<ResetValues> {
    using ModuleVisitor::handle;
    std::map<const Symbol *, ConstantValue> &known;
    explicit ResetValues(std::map<const Symbol *, ConstantValue> &known) : known(known) {}
    void handle(const AssignmentExpression &expr) {
        auto target = wholeSignal(expr.left());
        if (!target || expr.isCompound())
            return;
        EvalContext ctx(*target);
        if (auto value = expr.right().eval(ctx))
            known[target] = std::move(value);
    }
};

bool readyName(std::string_view name) {
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (lower.ends_with("_o"))
        lower.resize(lower.size() - 2);
    return lower == "pready" || lower.ends_with("_pready");
}
} // namespace

// IEEE 1800-2023 9.2.2.2.2 and 10.3.2. A continuous assignment and always @*
// follow the operands of their expressions, not the contents of a function.
AdviceList inspectHiddenInputs(const InstanceBodySymbol &body, const Report &report,
                               const analysis::AnalysisManager &manager) {
    HiddenInputs scan(report, manager);
    body.visit(scan);
    return std::move(scan.result);
}

// IEEE 1800-2023 9.2.2.2.2. always_comb runs once at time zero, while
// always @* waits for the first change.
AdviceList inspectTimeZero(const InstanceBodySymbol &body, const Report &report,
                           const analysis::AnalysisManager &manager) {
    TimeZero scan(report, manager);
    body.visit(scan);
    return std::move(scan.result);
}

AdviceList inspectResetReady(const InstanceBodySymbol &body, const Report &report,
                             const analysis::AnalysisManager &manager) {
    AdviceList result;
    std::vector<std::pair<const ValueSymbol *, const Expression *>> outputs;
    auto collect = [&](const ValueSymbol &signal) {
        if (readyName(signal.name) && signal.getType().getBitWidth() == 1)
            if (auto driver = continuousDriver(signal, manager))
                outputs.emplace_back(&signal, driver);
    };
    for (auto &net : body.membersOfType<NetSymbol>())
        collect(net);
    for (auto &variable : body.membersOfType<VariableSymbol>())
        collect(variable);
    if (outputs.empty())
        return result;

    // Follow a named completion such as access_done back to the ready signal.
    auto find = [&](auto &self, const Reads &scan, const ValueSymbol &ready,
                    int depth) -> SourceLocation {
        for (auto &item : scan.signals) {
            if (item.signal == &ready)
                return item.site;
            auto driver = depth < 3 ? continuousDriver(*item.signal, manager) : nullptr;
            if (!driver)
                continue;
            Reads next;
            driver->visit(next);
            if (self(self, next, ready, depth + 1))
                return item.site;
        }
        return {};
    };
    for (auto [ready, driver] : outputs) {
        for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
            auto reset = clockedReset(proc, body);
            if (!reset)
                continue;
            auto &branch = sequenceBody(sequenceBody(proc.getBody()).as<TimedStatement>().stmt)
                               .as<ConditionalStatement>();
            Reads normal;
            branch.ifFalse->visit(normal);
            auto use = find(find, normal, *ready, 0);
            if (!use)
                continue;
            // A peripheral that is always ready leaves the timing to its requester.
            EvalContext fixed(body);
            if (driver->eval(fixed))
                continue;
            ResetLevel level{manager, body, {}};
            ResetValues initial(level.known);
            branch.ifTrue.visit(initial);
            level.known[reset->signal] = SVInt(1, reset->activeLow ? 0 : 1, false);
            auto state = level.value(*driver);
            if (!state.isInteger() || (!state.hasUnknown() && !state.isTrue()))
                continue;
            auto range = driver->sourceRange;
            result.push_back(
                {"KL-RTL-062",
                 range.start(),
                 report.local(
                     "PREADY can be high while the registers are held in reset. Such a "
                     "transfer completes, but its write is lost. Keep PREADY low during "
                     "the reset.",
                     "レジスタのリセット中にも PREADY が 1 になり得ます。転送は完了しますが、"
                     "書き込みは失われます。リセット中は PREADY を 0 に保ってください。"),
                 {{"ready", ready->name},
                  {"reset", reset->signal->name},
                  {"activeLow", reset->activeLow}},
                 {{reset->site, report.local("register reset", "レジスタのリセット")},
                  {use, report.local("accepted transfer", "転送の受け付け")}},
                 range.end()});
            break;
        }
    }
    return result;
}
} // namespace kl
