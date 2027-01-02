// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "issues.h"
#include <algorithm>
#include <map>
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/Compilation.h>
#include <slang/ast/SystemSubroutine.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Handles give access to the object that they name, so a member or an event
// behind a copied handle still changes.
bool copiesValue(const FormalArgumentSymbol &arg) {
    auto &type = arg.getType().getCanonicalType();
    return arg.direction == ArgumentDirection::In &&
           (type.isNumeric() || type.isString() || type.isUnpackedStruct() ||
            type.isUnpackedUnion());
}

struct Writes : ASTVisitor<Writes, VisitFlags::AllGood> {
    std::set<const Symbol *> symbols;
    void target(const Expression &expr) {
        expr.visitSymbolReferences(
            [&](const Expression &, const Symbol &symbol) { symbols.insert(&symbol); });
    }
    void handle(const AssignmentExpression &expr) {
        target(expr.left());
        visitDefault(expr);
    }
    void handle(const UnaryExpression &expr) {
        if (OpInfo::isLValue(expr.op))
            target(expr.operand());
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine);
        auto system = std::get_if<CallExpression::SystemCallInfo>(&call.subroutine);
        auto args = call.arguments();
        for (size_t i = 0; i < args.size(); ++i)
            if (method ? (*method)->getArguments()[i]->direction != ArgumentDirection::In
                       : system->subroutine->hasOutputArgs(args))
                target(*args[i]);
        visitDefault(call);
    }
};

// IEEE 1800-2023 13.5.1. An input argument is a copy made at the call. Find
// waits whose condition or event reads only such copies.
struct CopiedWaits : ASTVisitor<CopiedWaits, VisitFlags::AllGood> {
    const SubroutineSymbol &task;
    const Report &report;
    AdviceList &result;
    std::set<const Symbol *> written, reported;
    CopiedWaits(const SubroutineSymbol &task, const Report &report, AdviceList &result)
        : task(task), report(report), result(result) {
        Writes writes;
        task.getBody().visit(writes);
        written = std::move(writes.symbols);
    }

    struct Sources : ASTVisitor<Sources, VisitFlags::Expressions> {
        const FormalArgumentSymbol *argument = nullptr;
        bool other = false;
        void handle(const CallExpression &) { other = true; }
        void handle(const HierarchicalValueExpression &) { other = true; }
        void handle(const NamedValueExpression &expr) {
            auto arg = expr.symbol.as_if<FormalArgumentSymbol>();
            if (arg && copiesValue(*arg))
                argument = argument ? argument : arg;
            else if (expr.symbol.kind != SymbolKind::Parameter &&
                     expr.symbol.kind != SymbolKind::EnumValue)
                other = true;
        }
    };

    const FormalArgumentSymbol *copied(const Expression &expr) const {
        Sources sources;
        expr.visit(sources);
        auto arg = sources.other ? nullptr : sources.argument;
        return arg && !written.contains(arg) ? arg : nullptr;
    }
    const FormalArgumentSymbol *copied(const TimingControl &timing) const {
        if (auto repeated = timing.as_if<RepeatedEventControl>())
            return copied(repeated->event);
        if (auto event = timing.as_if<SignalEventControl>())
            return copied(event->expr);
        auto list = timing.as_if<EventListControl>();
        const FormalArgumentSymbol *first = nullptr;
        if (list)
            for (auto item : list->events) {
                auto arg = copied(*item);
                if (!arg)
                    return nullptr;
                first = first ? first : arg;
            }
        return first;
    }

    void add(const FormalArgumentSymbol *arg, SourceRange site, std::string_view control) {
        if (!arg || !reported.insert(arg).second)
            return;
        result.push_back(
            {"KL-TB-041",
             site.start(),
             report.local("An input argument keeps the value that it had at the call, so this wait "
                          "does not see the signal change. Pass the signal by ref to an automatic "
                          "task or through a virtual interface.",
                          "input 引数は呼び出し時の値のままなので、この待ちは信号の変化に"
                          "気づきません。automatic なタスクに ref で渡すか、"
                          "仮想インターフェースを使ってください。"),
             {{"argument", arg->name}, {"task", task.name}, {"control", control}},
             {{arg->location, report.local("argument passed by value", "値渡しの引数")}},
             site.end()});
    }
    void handle(const WaitStatement &stmt) {
        add(copied(stmt.cond), stmt.cond.sourceRange, "wait");
        visitDefault(stmt);
    }
    void handle(const TimedStatement &stmt) {
        add(copied(stmt.timing), stmt.timing.sourceRange, "event");
        visitDefault(stmt);
    }
};

// IEEE 1800-2023 13.5. An output argument is copied to the caller when the
// task returns. A value that is overwritten before that reaches nobody.
struct LostOutputs : ASTVisitor<LostOutputs, VisitFlags::AllGood> {
    const SubroutineSymbol &task;
    const Report &report;
    AdviceList &result;
    std::set<const Symbol *> reported;
    LostOutputs(const SubroutineSymbol &task, const Report &report, AdviceList &result)
        : task(task), report(report), result(result) {}

    struct Write {
        const FormalArgumentSymbol *arg = nullptr;
        const AssignmentExpression *assign = nullptr;
    };
    static Write write(const Statement &stmt) {
        auto line = stmt.as_if<ExpressionStatement>();
        auto assign = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
        if (!assign || assign->isCompound() || assign->left().kind != ExpressionKind::NamedValue)
            return {};
        auto arg = assign->left().getSymbolReference()->as_if<FormalArgumentSymbol>();
        if (!arg || (arg->direction != ArgumentDirection::Out &&
                     arg->direction != ArgumentDirection::InOut))
            return {};
        return {arg, assign};
    }
    static std::string constant(const Expression &expr) {
        auto value = expr.unwrapImplicitConversions().getConstant();
        if (value && !value->bad())
            return value->toString();
        auto &plain = expr.unwrapImplicitConversions();
        if (auto literal = plain.as_if<IntegerLiteral>())
            return literal->getValue().toString();
        if (auto literal = plain.as_if<UnbasedUnsizedIntegerLiteral>())
            return literal->getValue().toString();
        return {};
    }

    struct Uses : ASTVisitor<Uses, VisitFlags::AllGood> {
        const Symbol &arg;
        bool found = false;
        explicit Uses(const Symbol &arg) : arg(arg) {}
        void handle(const NamedValueExpression &expr) { found |= &expr.symbol == &arg; }
        void handle(const ReturnStatement &) { found = true; }
        void handle(const DisableStatement &) { found = true; }
    };

    void handle(const StatementList &list) {
        for (size_t i = 0; i < list.list.size(); ++i) {
            auto first = write(*list.list[i]);
            if (!first.arg || reported.contains(first.arg))
                continue;
            bool waited = first.assign->timingControl && first.assign->isBlocking();
            for (size_t j = i + 1; j < list.list.size(); ++j) {
                auto stmt = list.list[j];
                // The wait can carry the next write, as in @(posedge clk) v = 0;
                if (auto timed = stmt->as_if<TimedStatement>()) {
                    waited = true;
                    stmt = &timed->stmt;
                }
                if (auto next = write(*stmt); next.arg == first.arg) {
                    Uses value(*first.arg);
                    next.assign->right().visit(value);
                    auto last = constant(next.assign->right());
                    if (waited && !value.found && !last.empty() &&
                        last != constant(first.assign->right()))
                        add(first, next);
                    break;
                }
                Uses uses(*first.arg);
                stmt->visit(uses);
                if (uses.found)
                    break;
                waited |= suspends(*stmt);
            }
        }
        visitDefault(list);
    }

    void add(const Write &first, const Write &next) {
        reported.insert(first.arg);
        auto site = first.assign->sourceRange;
        result.push_back(
            {"KL-TB-042",
             site.start(),
             report.local("An output argument reaches the caller only when the task returns. This "
                          "value is overwritten before that, so the caller never sees it. Use ref, "
                          "a virtual interface or the signal itself.",
                          "output 引数は、タスクが終わるときに呼び出し側へ渡ります。この値は"
                          "その前に上書きされるため、呼び出し側には見えません。"
                          "ref か仮想インターフェースを使うか、信号に直接代入してください。"),
             {{"argument", first.arg->name}, {"task", task.name}},
             {{next.assign->sourceRange.start(),
               report.local("value at the return", "終了時に渡る値")},
              {first.arg->location, report.local("output argument", "出力引数")}},
             site.end()});
    }
};

// How many executions of a task can overlap in one process: at most (peak), and
// still running after the statement (rest). Two is enough for the question.
struct Load {
    int peak = 0, rest = 0;
    void then(Load next) {
        peak = std::min(2, std::max(peak, rest + next.peak));
        rest = std::min(2, rest + next.rest);
    }
    void either(Load other) {
        peak = std::max(peak, other.peak);
        rest = std::max(rest, other.rest);
    }
};

struct Overlap {
    const SubroutineSymbol &task;
    // The load of each method followed so far. Call paths multiply with the
    // depth of the calls, so each body is read once. Recursion adds nothing.
    std::map<const SubroutineSymbol *, Load> known;
    explicit Overlap(const SubroutineSymbol &task) : task(task) {}

    Load method(const SubroutineSymbol &callee) {
        auto [it, first] = known.try_emplace(&callee);
        if (first)
            it->second = statement(callee.getBody());
        return it->second;
    }

    struct Calls : ASTVisitor<Calls, VisitFlags::AllGood> {
        Overlap &owner;
        Load load;
        explicit Calls(Overlap &owner) : owner(owner) {}
        void handle(const CallExpression &call) {
            visitDefault(call);
            auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine);
            if (!method)
                return;
            load.then(*method == &owner.task ? Load{1, 0} : owner.method(**method));
        }
    };

    template <typename T> Load calls(const T &item) {
        Calls calls(*this);
        item.visit(calls);
        return calls.load;
    }
    Load twice(const Statement &body) {
        auto load = statement(body);
        load.then(load);
        return load;
    }
    Load statement(const Statement &stmt) {
        Load load;
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list) {
                if (item->kind == StatementKind::WaitFork ||
                    item->kind == StatementKind::DisableFork)
                    load.rest = 0;
                load.then(statement(*item));
            }
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return statement(block->body);
            auto branch = [&](const Statement &item) {
                auto one = statement(item);
                load.peak = std::min(2, load.peak + one.peak);
                load.rest = std::min(2, load.rest + one.rest);
            };
            if (auto items = block->body.as_if<StatementList>())
                for (auto item : items->list)
                    branch(*item);
            else
                branch(block->body);
            if (block->blockKind != StatementBlockKind::JoinAll)
                load.rest = load.peak;
        } else if (auto s = stmt.as_if<TimedStatement>())
            return statement(s->stmt);
        else if (auto s = stmt.as_if<WaitStatement>())
            return statement(s->stmt);
        else if (auto s = stmt.as_if<ConditionalStatement>()) {
            load = statement(s->ifTrue);
            if (s->ifFalse)
                load.either(statement(*s->ifFalse));
        } else if (auto s = stmt.as_if<CaseStatement>()) {
            for (auto &item : s->items)
                load.either(statement(*item.stmt));
            if (s->defaultCase)
                load.either(statement(*s->defaultCase));
        } else if (auto s = stmt.as_if<ForLoopStatement>())
            return twice(s->body);
        else if (auto s = stmt.as_if<ForeachLoopStatement>())
            return twice(s->body);
        else if (auto s = stmt.as_if<RepeatLoopStatement>())
            return twice(s->body);
        else if (auto s = stmt.as_if<WhileLoopStatement>())
            return twice(s->body);
        else if (auto s = stmt.as_if<DoWhileLoopStatement>())
            return twice(s->body);
        else if (auto s = stmt.as_if<ForeverLoopStatement>())
            return twice(s->body);
        else
            return calls(stmt);
        return load;
    }
};

// UVM makes one object of the selected test. Other classes can have any number.
bool isTest(const Symbol &symbol) {
    for (auto type = symbol.as_if<ClassType>(); type;) {
        if (type->name == "uvm_test")
            return true;
        auto base = type->getBaseClass();
        type = base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
    }
    return false;
}

// Add up the processes that can run the task at the same time.
struct Callers : ASTVisitor<Callers, VisitFlags::AllGood> {
    Overlap overlap;
    int places = 0;
    bool everywhere = false;
    explicit Callers(const SubroutineSymbol &task) : overlap(task) {}

    void handle(const InstanceSymbol &instance) {
        // A task of a module belongs to one instance. Others are shared.
        if (everywhere && !instance.body.isUninstantiated())
            visitDefault(instance);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void handle(const ProceduralBlockSymbol &block) {
        places += overlap.statement(block.getBody()).peak;
    }
    void handle(const SubroutineSymbol &method) {
        auto scope = method.getParentScope();
        auto owner = scope ? &scope->asSymbol() : nullptr;
        if (owner && owner->kind == SymbolKind::ClassType && !isTest(*owner) &&
            overlap.method(method).peak)
            places += 2;
    }
};

// IEEE 1800-2023 9.6.2. Disabling a task, or a block inside a task, ends every
// concurrent execution of it, not only the one that runs the statement.
struct SharedDisables : ASTVisitor<SharedDisables, VisitFlags::AllGood> {
    const SubroutineSymbol &task;
    const Report &report;
    AdviceList &result;
    std::map<const Symbol *, const Statement *> blocks;
    std::vector<const BlockStatement *> open;
    struct Use {
        const DisableStatement *stmt;
        const Symbol *target;
        bool inside;
    };
    std::vector<Use> uses;
    SharedDisables(const SubroutineSymbol &task, const Report &report, AdviceList &result)
        : task(task), report(report), result(result) {}

    void handle(const BlockStatement &block) {
        if (block.blockSymbol)
            blocks[block.blockSymbol] = &block.body;
        open.push_back(&block);
        visitDefault(block);
        open.pop_back();
    }
    void handle(const DisableStatement &stmt) {
        auto target = stmt.target.as_if<ArbitrarySymbolExpression>();
        if (!target)
            return;
        bool inside = target->symbol == &task;
        for (auto block : open)
            inside |= block->blockSymbol == target->symbol;
        uses.push_back({&stmt, target->symbol, inside});
    }

    void finish() {
        for (auto &use : uses) {
            auto block = blocks.find(use.target);
            const bool whole = use.target == &task;
            if (!whole && block == blocks.end())
                continue;
            // Executions overlap only if one of them waits.
            if (!suspends(whole ? task.getBody() : *block->second))
                continue;
            auto site = use.stmt->sourceRange;
            result.push_back(
                {"KL-TB-044",
                 site.start(),
                 report.local("disable ends every running call of this task or block, also those "
                              "of other processes and objects. To leave only this call, use "
                              "return, break or continue.",
                              "disable は、このタスクやブロックのほかの実行中の呼び出しも"
                              "終了させます。別のプロセスやオブジェクトの分も対象です。"
                              "この呼び出しだけを終えるには return、break、continue を"
                              "使ってください。"),
                 {{"target", use.target->name},
                  {"task", task.name},
                  {"kind", whole ? "task" : "block"},
                  {"inside", use.inside}},
                 {{use.target->location, report.local("disabled name", "無効化する対象")}},
                 site.end()});
        }
    }
};
} // namespace

AdviceList inspectTaskArguments(const SubroutineSymbol &task, const Report &report) {
    AdviceList result;
    if (task.subroutineKind != SubroutineKind::Task || task.flags.has(MethodFlags::DPIImport))
        return result;
    if (report.opts.enabled("KL-TB-041")) {
        CopiedWaits waits(task, report, result);
        task.getBody().visit(waits);
    }
    if (report.opts.enabled("KL-TB-042")) {
        LostOutputs outputs(task, report, result);
        task.getBody().visit(outputs);
    }
    return result;
}

AdviceList inspectSharedDisable(const SubroutineSymbol &task, const Report &report) {
    AdviceList result;
    if (task.subroutineKind != SubroutineKind::Task || task.flags.has(MethodFlags::DPIImport))
        return result;
    SharedDisables disables(task, report, result);
    task.getBody().visit(disables);
    if (disables.uses.empty())
        return result;
    // Any number of objects can run a method. For another task, look for two
    // callers that can overlap.
    auto owner = &task.getParentScope()->asSymbol();
    while (owner->kind == SymbolKind::GenerateBlock ||
           owner->kind == SymbolKind::GenerateBlockArray)
        owner = &owner->getParentScope()->asSymbol();
    if (isTest(*owner))
        return result;
    if (owner->kind != SymbolKind::ClassType) {
        Callers callers(task);
        auto body = owner->as_if<InstanceBodySymbol>();
        callers.everywhere = !body;
        if (body)
            body->visit(callers);
        else
            owner->getParentScope()->getCompilation().getRoot().visit(callers);
        if (callers.places < 2)
            return result;
    }
    disables.finish();
    return result;
}
} // namespace kl
