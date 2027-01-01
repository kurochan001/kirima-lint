// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "handbook.h"
#include "suite_checks.h"
#include <algorithm>
#include <slang/ast/EvalContext.h>
#include <slang/ast/HierarchicalReference.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::optional<double> constantDelay(const TimingControl *timing, const Scope &scope) {
    auto delay = timing ? timing->as_if<DelayControl>() : nullptr;
    if (!delay)
        return std::nullopt;
    EvalContext ctx(scope.asSymbol());
    auto value = delay->expr.eval(ctx);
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

// The timing controls in the body of a loop that has no end of its own.
struct Loop : ASTVisitor<Loop, VisitFlags::AllGood> {
    const DelayControl *delay = nullptr;
    const Symbol *signal = nullptr;
    bool waits = false;
    bool leaves = false;
    void handle(const DelayControl &control) {
        if (!delay)
            delay = &control;
    }
    void handle(const SignalEventControl &) { waits = true; }
    void handle(const ImplicitEventControl &) { waits = true; }
    void handle(const CycleDelayControl &) { waits = true; }
    void handle(const WaitStatement &) { waits = true; }
    void handle(const WaitForkStatement &) { waits = true; }
    void handle(const WaitOrderStatement &) { waits = true; }
    void handle(const BreakStatement &) { leaves = true; }
    void handle(const ReturnStatement &) { leaves = true; }
    void handle(const DisableStatement &) { leaves = true; }
    void handle(const AssignmentExpression &expr) {
        if (!signal)
            signal = wholeSignal(expr.left());
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        // A called task can wait for an event of its own.
        if (!call.isSystemCall() && call.getSubroutineKind() == SubroutineKind::Task)
            waits = true;
        visitDefault(call);
    }
    bool endless() const { return delay && !waits && !leaves; }
};

// An unknown system task makes the whole statement invalid for slang. Visit it
// too, so that a $finish next to a VPI task is not missed.
struct Run : ASTVisitor<Run, VisitFlags::AllGood | VisitFlags::Bad> {
    struct Generator {
        const DelayControl *delay;
        const Symbol *signal;
        SourceLocation process;
        std::string_view kind;
    };
    std::vector<Generator> generators;
    bool ends = false;
    bool disables = false;

    void handle(const InstanceSymbol &instance) {
        // A program ends the simulation when its initial procedures end.
        ends |= instance.getDefinition().definitionKind == DefinitionKind::Program;
        if (!instance.body.isUninstantiated())
            visitDefault(instance);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void handle(const CallExpression &call) {
        auto name = call.getSubroutineName();
        ends |= name == "$finish" || name == "$stop" || name == "$fatal" || name == "$exit" ||
                name == "run_test";
        visitDefault(call);
    }
    void handle(const InvalidStatement &stmt) {
        if (stmt.child)
            stmt.child->visit(*this);
    }
    void handle(const DisableStatement &) { disables = true; }
    void handle(const DisableForkStatement &) { disables = true; }
    void add(const Statement &body, SourceLocation process, std::string_view kind) {
        Loop loop;
        body.visit(loop);
        if (loop.endless())
            generators.push_back({loop.delay, loop.signal, process, kind});
    }
    void handle(const ProceduralBlockSymbol &block) {
        if (block.procedureKind == ProceduralBlockKind::Always && !block.isFromAssertion)
            add(block.getBody(), block.location, "always");
        visitDefault(block);
    }
    void handle(const ForeverLoopStatement &loop) {
        add(loop.body, loop.sourceRange.start(), "forever");
        visitDefault(loop);
    }
};
} // namespace

// IEEE 1800-2023 4.4 and 20.2. A simulation without $finish ends only when no
// event is left. A process that always schedules its next event prevents that.
AdviceList inspectEndlessRun(const RootSymbol &root, const Context &ctx) {
    auto &report = ctx.report;
    Run run;
    root.visit(run);
    if (run.ends)
        return {};
    for (auto &item : run.generators) {
        // Another process can stop a forever loop, but not an always procedure.
        // One finding is enough, so take the first one that the profile covers.
        if ((run.disables && item.kind == "forever") ||
            !ctx.applies(item.delay->sourceRange.start(), "KL-TB-047"))
            continue;
        Json evidence = {{"process", item.kind}, {"termination", "none"}};
        if (item.signal)
            evidence["signal"] = item.signal->name;
        return {{"KL-TB-047",
                 item.delay->sourceRange.start(),
                 report.local("This process schedules events forever and the analyzed sources never "
                              "call $finish. The simulation does not end by itself.",
                              "この処理はイベントを作り続けますが、解析したソースに $finish の"
                              "呼び出しがありません。シミュレーションは自然には終わりません。"),
                 std::move(evidence),
                 {{item.process, report.local("endless process", "終わらない処理")}},
                 item.delay->sourceRange.end()}};
    }
    return {};
}

namespace {
struct Change {
    const ValueSymbol *signal;
    std::optional<int64_t> value;
    SourceRange range;
};

struct Waiter {
    enum Kind { Level, Repeat, Edge } kind;
    const void *process;
    SourceLocation site;
    const Expression *condition = nullptr;
    std::vector<std::pair<const ValueSymbol *, EdgeKind>> events;
    // An always @(v) usually needs only the last value, so skip a plain @(v) there.
    bool counts = true;
};

void addEvents(const TimingControl &timing, Waiter &waiter) {
    if (auto list = timing.as_if<EventListControl>()) {
        for (auto event : list->events)
            addEvents(*event, waiter);
    } else if (auto event = timing.as_if<SignalEventControl>())
        if (auto signal = wholeSignal(event->expr); signal && !event->iffCondition)
            waiter.events.emplace_back(signal, event->edge);
}

struct Waiters : ModuleVisitor<Waiters> {
    using ModuleVisitor::handle;
    std::vector<Waiter> all;
    std::vector<std::pair<const Statement *, const void *>> processes;
    const void *process = nullptr;
    bool always = false;
    void handle(const ClassType &) {}
    void handle(const GenericClassDefSymbol &) {}
    void handle(const ProceduralBlockSymbol &block) {
        if (block.isFromAssertion)
            return;
        process = &block;
        always = block.procedureKind != ProceduralBlockKind::Initial;
        if (block.procedureKind == ProceduralBlockKind::Initial ||
            block.procedureKind == ProceduralBlockKind::Always)
            processes.emplace_back(&block.getBody(), process);
        visitDefault(block);
    }
    void handle(const SubroutineSymbol &method) {
        process = &method;
        always = false;
        if (method.subroutineKind == SubroutineKind::Task)
            processes.emplace_back(&method.getBody(), process);
        visitDefault(method);
    }
    void handle(const WaitStatement &stmt) {
        all.push_back({Waiter::Level, process, stmt.sourceRange.start(), &stmt.cond, {}});
        visitDefault(stmt);
    }
    void handle(const RepeatLoopStatement &stmt) {
        auto body = &sequenceBody(stmt.body);
        auto wait = body->as_if<TimedStatement>();
        if (wait && wait->stmt.kind == StatementKind::Empty) {
            Waiter waiter{Waiter::Repeat, process, stmt.sourceRange.start(), nullptr, {}};
            addEvents(wait->timing, waiter);
            all.push_back(std::move(waiter));
            return;
        }
        visitDefault(stmt);
    }
    void handle(const TimedStatement &stmt) {
        Waiter waiter{Waiter::Edge, process, stmt.timing.sourceRange.start(), nullptr, {}};
        waiter.counts = !always;
        addEvents(stmt.timing, waiter);
        if (!waiter.events.empty())
            all.push_back(std::move(waiter));
        visitDefault(stmt);
    }
    void handle(const RepeatedEventControl &control) {
        Waiter waiter{Waiter::Repeat, process, control.sourceRange.start(), nullptr, {}};
        addEvents(control.event, waiter);
        all.push_back(std::move(waiter));
    }
};

// The result of a simple test of one signal, such as v, !v or v == 3.
std::optional<bool> holds(const Expression &expr, const ValueSymbol &signal, int64_t value,
                          const Scope &scope) {
    auto &test = expr.unwrapImplicitConversions();
    if (wholeSignal(test) == &signal)
        return value != 0;
    if (auto unary = test.as_if<UnaryExpression>();
        unary && (unary->op == UnaryOperator::LogicalNot ||
                  (unary->op == UnaryOperator::BitwiseNot && signal.getType().getBitWidth() == 1))) {
        auto inner = holds(unary->operand(), signal, value, scope);
        return inner ? std::optional(!*inner) : std::nullopt;
    }
    auto binary = test.as_if<BinaryExpression>();
    if (!binary || (binary->op != BinaryOperator::Equality &&
                    binary->op != BinaryOperator::CaseEquality &&
                    binary->op != BinaryOperator::Inequality &&
                    binary->op != BinaryOperator::CaseInequality))
        return std::nullopt;
    const bool left = wholeSignal(binary->left()) == &signal;
    if (!left && wholeSignal(binary->right()) != &signal)
        return std::nullopt;
    auto other = constantInt(left ? binary->right() : binary->left(), scope);
    if (!other)
        return std::nullopt;
    const bool equal =
        binary->op == BinaryOperator::Equality || binary->op == BinaryOperator::CaseEquality;
    return (value == *other) == equal;
}

// IEEE 1800-2023 4.6, 9.4.2 and 9.4.3. A process that runs on without a timing
// control can change a signal twice before any waiting process runs.
struct HiddenChanges {
    const InstanceBodySymbol &body;
    const Report &report;
    const std::vector<Waiter> &waiters;
    AdviceList &result;
    const void *process = nullptr;
    std::vector<Change> burst;
    std::set<SourceLocation> reported;

    void emit(const Change &hidden, const Change &last, const Waiter &waiter,
              std::string_view form) {
        if (!reported.insert(last.range.start()).second)
            return;
        result.push_back(
            {"KL-TB-048",
             last.range.start(),
             form == "level"
                 ? report.local("No time passes between these two changes, so a process that waits "
                                "for the earlier value can miss it. Hold the value until the "
                                "waiting process has run.",
                                "2 つの変更の間に時間が進まないため、先の値を待つ処理が"
                                "見逃すことがあります。待つ側が動くまで値を保ってください。")
                 : report.local("No time passes between these two events, so a waiting process can "
                                "see only one of them. Separate them with a delay or an event.",
                                "2 つのイベントの間に時間が進まないため、待つ側には 1 回しか"
                                "見えないことがあります。遅延かイベントで間を空けてください。"),
             {{"form", form}, {"signal", last.signal->name}, {"earlier", hidden.signal->name}},
             {{hidden.range.start(), report.local("earlier change", "先の変更")},
              {waiter.site, report.local("waiting process", "待っている処理")}},
             last.range.end()});
    }

    void level(const Waiter &waiter) {
        for (size_t i = 0; i < burst.size(); ++i) {
            auto &first = burst[i];
            if (!first.value)
                continue;
            auto before = holds(*waiter.condition, *first.signal, *first.value, body);
            if (!before || !*before)
                continue;
            const Change *last = nullptr;
            for (size_t j = i + 1; j < burst.size(); ++j)
                if (burst[j].signal == first.signal)
                    last = &burst[j];
            if (!last || !last->value)
                continue;
            auto after = holds(*waiter.condition, *last->signal, *last->value, body);
            if (after && !*after)
                emit(first, *last, waiter, "level");
        }
    }

    // An event of the waiter that this change certainly causes, once the signal
    // held another value before.
    static bool matches(const Change &change, EdgeKind edge) {
        if (!change.value)
            return false;
        if (edge == EdgeKind::PosEdge)
            return *change.value & 1;
        if (edge == EdgeKind::NegEdge)
            return !(*change.value & 1);
        return true;
    }

    void events(const Waiter &waiter) {
        const Change *earlier = nullptr;
        std::map<const ValueSymbol *, int64_t> values;
        for (auto &change : burst) {
            auto known = values.find(change.signal);
            const bool same =
                known != values.end() && change.value && known->second == *change.value;
            if (change.value)
                values[change.signal] = *change.value;
            auto hit = std::ranges::any_of(waiter.events, [&](auto &event) {
                return event.first == change.signal && matches(change, event.second) &&
                       (waiter.counts || event.second != EdgeKind::None);
            });
            if (!hit || same)
                continue;
            if (earlier && (waiter.kind == Waiter::Repeat || earlier->signal == change.signal)) {
                emit(*earlier, change, waiter, waiter.kind == Waiter::Repeat ? "repeat" : "edge");
                return;
            }
            earlier = &change;
        }
    }

    void flush() {
        if (burst.size() > 1)
            for (auto &waiter : waiters) {
                if (waiter.process == process)
                    continue;
                if (waiter.kind == Waiter::Level)
                    level(waiter);
                else
                    events(waiter);
            }
        burst.clear();
    }

    void separate(const Statement *stmt) {
        flush();
        if (stmt)
            scan(*stmt);
        flush();
    }

    void scan(const Statement &stmt) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                scan(*item);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return scan(block->body);
            flush();
            if (auto list = block->body.as_if<StatementList>())
                for (auto item : list->list)
                    separate(item);
            else
                separate(&block->body);
        } else if (auto line = stmt.as_if<ExpressionStatement>()) {
            auto assign = line->expr.as_if<AssignmentExpression>();
            if (assign && assign->timingControl && assign->isBlocking())
                return flush();
            if (assign && assign->isBlocking()) {
                auto signal = wholeSignal(assign->left());
                if (signal && signal->kind == SymbolKind::Variable && inModule(*signal) &&
                    signal->getType().isIntegral()) {
                    auto value = assign->isCompound() ? std::nullopt
                                                      : constantInt(assign->right(), body);
                    burst.push_back({signal, value, assign->sourceRange});
                }
                return;
            }
            auto call = line->expr.as_if<CallExpression>();
            if (call && !call->isSystemCall())
                flush();
        } else if (auto wait = stmt.as_if<TimedStatement>()) {
            flush();
            scan(wait->stmt);
        } else if (auto wait = stmt.as_if<WaitStatement>()) {
            flush();
            scan(wait->stmt);
        } else if (auto cond = stmt.as_if<ConditionalStatement>()) {
            separate(&cond->ifTrue);
            separate(cond->ifFalse);
        } else if (auto sel = stmt.as_if<CaseStatement>()) {
            for (auto &item : sel->items)
                separate(item.stmt);
            separate(sel->defaultCase);
        } else if (auto loop = stmt.as_if<ForLoopStatement>()) {
            separate(&loop->body);
        } else if (auto loop = stmt.as_if<ForeachLoopStatement>()) {
            separate(&loop->body);
        } else if (auto loop = stmt.as_if<RepeatLoopStatement>()) {
            separate(&loop->body);
        } else if (auto loop = stmt.as_if<WhileLoopStatement>()) {
            separate(&loop->body);
        } else if (auto loop = stmt.as_if<DoWhileLoopStatement>()) {
            separate(&loop->body);
        } else if (auto loop = stmt.as_if<ForeverLoopStatement>()) {
            separate(&loop->body);
        } else if (stmt.kind != StatementKind::Empty &&
                   stmt.kind != StatementKind::VariableDeclaration &&
                   stmt.kind != StatementKind::EventTrigger)
            flush();
    }
};
} // namespace

AdviceList inspectHiddenChanges(const InstanceBodySymbol &body, const Report &report) {
    Waiters waiters;
    body.visit(waiters);
    AdviceList result;
    HiddenChanges scan{body, report, waiters.all, result, nullptr, {}, {}};
    if (!waiters.all.empty())
        for (auto &[stmt, process] : waiters.processes) {
            scan.process = process;
            scan.scan(*stmt);
            scan.flush();
        }
    return result;
}

namespace {
// IEEE 1800-2023 14.16. A synchronous drive updates the signal in the Re-NBA
// region at the output skew. The Active region of that time step still reads
// the old value.
struct DriveReads {
    const Scope &scope;
    const Report &report;
    AdviceList &result;
    struct Drive {
        const ClockVarSymbol *var;
        const Symbol *signal;
        SourceRange range;
        double elapsed;
        double skew; // -1: only the time step of the drive itself is known
    };
    struct State {
        std::vector<Drive> drives;
        bool aligned = false; // no time has passed since the clocking event
    };

    static const Symbol *base(const Expression &expr) {
        auto &value = expr.unwrapImplicitConversions();
        if (auto element = value.as_if<ElementSelectExpression>())
            return base(element->value());
        if (auto range = value.as_if<RangeSelectExpression>())
            return base(range->value());
        return value.getSymbolReference();
    }

    double skewOf(const ClockVarSymbol &var) const {
        auto owner = var.getParentScope();
        auto block = owner ? owner->asSymbol().as_if<ClockingBlockSymbol>() : nullptr;
        if (!block || owner->getTimeScale() != scope.getTimeScale())
            return -1;
        auto skew = var.outputSkew.hasValue() ? var.outputSkew : block->getDefaultOutputSkew();
        if (!skew.hasValue())
            return 0;
        auto delay = skew.edge == EdgeKind::None ? constantDelay(skew.delay, *owner) : std::nullopt;
        return delay ? *delay : -1;
    }

    struct Reads : ASTVisitor<Reads, VisitFlags::Expressions> {
        DriveReads &owner;
        State &state;
        Reads(DriveReads &owner, State &state) : owner(owner), state(state) {}
        void handle(const AssignmentExpression &expr) { expr.right().visit(*this); }
        void handle(const NamedValueExpression &expr) { owner.read(expr, expr.symbol, state); }
        void handle(const HierarchicalValueExpression &expr) {
            owner.read(expr, expr.symbol, state);
        }
        void handle(const MemberAccessExpression &expr) {
            owner.read(expr, expr.member, state);
            visitDefault(expr);
        }
        void handle(const CallExpression &call) {
            // These print the values at the end of the time step.
            auto name = call.getSubroutineName();
            if (!name.starts_with("$strobe") && !name.starts_with("$monitor") &&
                !name.starts_with("$fstrobe") && !name.starts_with("$fmonitor"))
                visitDefault(call);
        }
    };

    void read(const Expression &expr, const Symbol &symbol, State &state) {
        for (auto it = state.drives.begin(); it != state.drives.end(); ++it) {
            // A read between the event and the skew plainly sees the old value.
            if (it->signal != &symbol || (it->elapsed > 0 && it->elapsed != it->skew))
                continue;
            result.push_back(
                {"KL-TB-049",
                 expr.sourceRange.start(),
                 report.local("The synchronous drive has not updated this signal yet, so this "
                              "reads the old value. Wait until after the output skew.",
                              "同期駆動による更新より前なので、この信号からは古い値を読みます。"
                              "出力スキューより後まで待ってから読んでください。"),
                 {{"clockvar", it->var->name},
                  {"signal", symbol.name},
                  {"elapsed", it->elapsed},
                  {"skew", it->skew < 0 ? Json(nullptr) : Json(it->skew)}},
                 {{it->range.start(), report.local("synchronous drive", "同期駆動")},
                  {it->var->location, report.local("clocking output", "クロッキングの出力")}},
                 expr.sourceRange.end()});
            state.drives.erase(it);
            return;
        }
    }

    void check(const Expression &expr, State &state) {
        if (state.drives.empty())
            return;
        Reads reads(*this, state);
        expr.visit(reads);
    }

    void pass(const TimingControl &timing, State &state) {
        if (auto delay = constantDelay(&timing, scope)) {
            if (*delay > 0)
                state.aligned = false;
            for (auto &item : state.drives)
                item.elapsed += *delay;
            std::erase_if(state.drives,
                          [](auto &item) { return item.elapsed > std::max(item.skew, 0.0); });
            return;
        }
        state.drives.clear();
        auto event = timing.as_if<SignalEventControl>();
        auto symbol = event ? event->expr.getSymbolReference() : nullptr;
        state.aligned = timing.kind == TimingControlKind::CycleDelay ||
                        (symbol && symbol->kind == SymbolKind::ClockingBlock);
    }

    void line(const Expression &expr, State &state) {
        auto assign = expr.as_if<AssignmentExpression>();
        auto target = assign && assign->isNonBlocking() ? base(assign->left()) : nullptr;
        auto var = target ? target->as_if<ClockVarSymbol>() : nullptr;
        check(expr, state);
        if (var) {
            auto init = var->getInitializer();
            auto signal = init ? base(*init) : nullptr;
            std::erase_if(state.drives, [&](auto &item) { return item.var == var; });
            if (signal)
                state.drives.push_back({var, signal, assign->sourceRange, 0,
                                        state.aligned && !assign->timingControl ? skewOf(*var)
                                                                                : -1});
            return;
        }
        auto call = expr.as_if<CallExpression>();
        if ((assign && assign->isBlocking() && assign->timingControl) ||
            (call && !call->isSystemCall() && call->getSubroutineKind() == SubroutineKind::Task))
            state = {};
    }

    static State join(const State &a, const State &b) {
        State both;
        both.aligned = a.aligned && b.aligned;
        for (auto &item : a.drives)
            if (std::ranges::any_of(b.drives, [&](auto &other) {
                    return other.range == item.range && other.elapsed == item.elapsed;
                }))
                both.drives.push_back(item);
        return both;
    }

    void scan(const Statement &stmt, State &state) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                scan(*item, state);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return scan(block->body, state);
            auto branch = [&](const Statement &body) {
                State own;
                scan(body, own);
            };
            if (auto list = block->body.as_if<StatementList>())
                for (auto item : list->list)
                    branch(*item);
            else
                branch(block->body);
            if (block->blockKind != StatementBlockKind::JoinNone)
                state = {};
        } else if (auto timed = stmt.as_if<TimedStatement>()) {
            pass(timed->timing, state);
            scan(timed->stmt, state);
        } else if (auto item = stmt.as_if<ExpressionStatement>()) {
            line(item->expr, state);
        } else if (auto decl = stmt.as_if<VariableDeclStatement>()) {
            auto init = decl->symbol.getInitializer();
            if (init && decl->symbol.lifetime == VariableLifetime::Automatic)
                check(*init, state);
        } else if (auto cond = stmt.as_if<ConditionalStatement>()) {
            for (auto &item : cond->conditions)
                check(*item.expr, state);
            State taken = state, other = state;
            scan(cond->ifTrue, taken);
            if (cond->ifFalse)
                scan(*cond->ifFalse, other);
            state = join(taken, other);
        } else if (auto assertion = stmt.as_if<ImmediateAssertionStatement>()) {
            if (!assertion->isDeferred)
                check(assertion->cond, state);
        } else if (stmt.kind != StatementKind::Empty && stmt.kind != StatementKind::EventTrigger) {
            struct Bodies : ASTVisitor<Bodies, VisitFlags::Statements> {
                DriveReads &owner;
                explicit Bodies(DriveReads &owner) : owner(owner) {}
                void handle(const StatementList &list) {
                    State own;
                    owner.scan(list, own);
                }
            } bodies(*this);
            state = {};
            stmt.visit(bodies);
        }
    }
};
} // namespace

AdviceList inspectDriveReads(const Statement &process, const Scope &scope, const Report &report) {
    AdviceList result;
    DriveReads::State state;
    DriveReads{scope, report, result}.scan(process, state);
    return result;
}

namespace {
// Anything that can let time pass or start other processes.
struct Blocking : ASTVisitor<Blocking, VisitFlags::AllGood> {
    bool found = false;
    void handle(const TimedStatement &) { found = true; }
    void handle(const WaitStatement &) { found = true; }
    void handle(const WaitForkStatement &) { found = true; }
    void handle(const WaitOrderStatement &) { found = true; }
    void handle(const BlockStatement &block) {
        found |= block.blockKind != StatementBlockKind::Sequential;
        visitDefault(block);
    }
    void handle(const AssignmentExpression &expr) {
        found |= expr.timingControl && expr.isBlocking();
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        found |= !call.isSystemCall() && call.getSubroutineKind() == SubroutineKind::Task;
        visitDefault(call);
    }
};

// The last statements of a procedure, with nested begin blocks opened.
void flatten(const Statement &stmt, std::vector<const Statement *> &items) {
    if (auto list = stmt.as_if<StatementList>()) {
        for (auto item : list->list)
            flatten(*item, items);
        return;
    }
    auto block = stmt.as_if<BlockStatement>();
    if (block && block->blockKind == StatementBlockKind::Sequential)
        return flatten(block->body, items);
    items.push_back(&stmt);
}

struct Initials : ModuleVisitor<Initials> {
    using ModuleVisitor::handle;
    std::vector<const ProceduralBlockSymbol *> blocks;
    void handle(const ClassType &) {}
    void handle(const SubroutineSymbol &) {}
    void handle(const ProceduralBlockSymbol &block) {
        if (block.procedureKind == ProceduralBlockKind::Initial && !block.isFromAssertion)
            blocks.push_back(&block);
    }
};
} // namespace

// IEEE 1800-2023 24.3. A program ends once all its initial procedures end, and
// this also ends the processes that they started.
AdviceList inspectProgramForks(const InstanceBodySymbol &body, const Report &report) {
    if (body.getDefinition().definitionKind != DefinitionKind::Program)
        return {};
    Initials initials;
    body.visit(initials);
    // Another procedure can keep the program running long enough.
    if (initials.blocks.size() != 1)
        return {};
    std::vector<const Statement *> items;
    flatten(initials.blocks.front()->getBody(), items);
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        auto block = (*it)->as_if<BlockStatement>();
        if (!block) {
            Blocking blocking;
            (*it)->visit(blocking);
            if (blocking.found)
                return {};
            continue;
        }
        if (block->blockKind != StatementBlockKind::JoinNone)
            return {};
        auto range = block->syntax ? block->syntax->sourceRange() : block->sourceRange;
        return {{"KL-TB-052",
                 range.start(),
                 report.local("The program ends right after this fork, and that ends the started "
                              "processes. Add wait fork, or wait for their result.",
                              "この fork の直後に program が終わり、起動した処理も終わります。"
                              "wait fork を加えるか、処理の結果を待ってください。"),
                 {{"program", body.getDefinition().name}, {"join", "join_none"}},
                 {{initials.blocks.front()->location,
                   report.local("only initial procedure", "program 内で唯一の initial")}},
                 range.start() + 4}};
    }
    return {};
}

namespace {
struct Casts : ASTVisitor<Casts, VisitFlags::AllGood> {
    struct Ignored {
        const CallExpression *call;
        const Symbol *target;
    };
    std::vector<Ignored> ignored;
    std::set<const Symbol *> tested;

    static const Symbol *symbolOf(const Expression &expr) {
        auto value = &expr.unwrapImplicitConversions();
        if (auto copy = value->as_if<AssignmentExpression>())
            value = &copy->left();
        return value->getSymbolReference();
    }
    static bool isNull(const Expression &expr) {
        return expr.unwrapImplicitConversions().kind == ExpressionKind::NullLiteral;
    }
    void handle(const BinaryExpression &expr) {
        if (isNull(expr.left()))
            tested.insert(symbolOf(expr.right()));
        if (isNull(expr.right()))
            tested.insert(symbolOf(expr.left()));
        visitDefault(expr);
    }
    void handle(const ConditionalStatement &stmt) {
        for (auto &item : stmt.conditions)
            tested.insert(symbolOf(*item.expr));
        visitDefault(stmt);
    }
    void handle(const ExpressionStatement &stmt) {
        auto call = stmt.expr.as_if<CallExpression>();
        if (call && call->isSystemCall() && call->getSubroutineName() == "$cast" && stmt.syntax &&
            stmt.syntax->kind == syntax::SyntaxKind::VoidCastedCallStatement &&
            call->arguments().size() == 2)
            ignored.push_back({call, symbolOf(*call->arguments()[0])});
        visitDefault(stmt);
    }
};
} // namespace

// IEEE 1800-2023 6.24.2 and 8.16. As a function, $cast returns 0 without any
// message when it fails, and leaves the destination as it was.
AdviceList inspectIgnoredCasts(const Statement &process, const Report &report) {
    Casts casts;
    process.visit(casts);
    AdviceList result;
    for (auto &[call, target] : casts.ignored) {
        if (!target || casts.tested.contains(target))
            continue;
        auto &type = call->arguments()[0]->type->getCanonicalType();
        auto range = invocationRange(*call);
        result.push_back(
            {"KL-TB-053",
             range.start(),
             report.local("A failed $cast leaves the destination unchanged, and this discards the "
                          "only sign of it. Check the result, or call $cast as a task.",
                          "$cast に失敗しても代入先は元の値のままで、失敗を示す戻り値も"
                          "捨てています。結果を確認するか、タスクとして呼んでください。"),
             {{"destination", target->name},
              {"kind", type.isClass() ? "class" : type.isEnum() ? "enum" : "other"}},
             {{target->location, report.local("destination", "代入先")}},
             range.end()});
    }
    return result;
}
} // namespace kl
