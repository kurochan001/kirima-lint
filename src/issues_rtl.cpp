// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "evaluated.h"
#include "handbook.h"
#include "issues.h"
#include <map>
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxPrinter.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

std::string sourceText(const Expression &expr) {
    if (!expr.syntax)
        return {};
    auto text = syntax::SyntaxPrinter().setIncludeComments(false).print(*expr.syntax).str();
    std::string result;
    for (char c : text) {
        const bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
        if (!space)
            result += c;
        else if (!result.empty() && result.back() != ' ')
            result += ' ';
    }
    while (!result.empty() && result.back() == ' ')
        result.pop_back();
    return result;
}

namespace {
bool waits(const TimingControl &timing) {
    if (auto delay = timing.as_if<DelayControl>()) {
        auto literal = delay->expr.unwrapImplicitConversions().as_if<IntegerLiteral>();
        return !literal || bool(literal->getValue() != 0);
    }
    return timing.kind != TimingControlKind::Invalid;
}

struct Suspends : ASTVisitor<Suspends, VisitFlags::AllGood> {
    bool found = false;
    void handle(const TimedStatement &stmt) {
        found |= waits(stmt.timing);
        if (!found)
            visitDefault(stmt);
    }
    void handle(const WaitStatement &) { found = true; }
    void handle(const WaitForkStatement &) { found = true; }
    void handle(const WaitOrderStatement &) { found = true; }
    void handle(const AssignmentExpression &expr) {
        found |= expr.timingControl && expr.isBlocking() && waits(*expr.timingControl);
    }
    void handle(const CallExpression &call) {
        // A called task may wait. Follow it once; recursion adds nothing new.
        auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine);
        if (method && *method && (*method)->subroutineKind == SubroutineKind::Task &&
            !(*method)->flags.has(MethodFlags::DPIImport) && entered.insert(*method).second)
            (*method)->getBody().visit(*this);
    }
    std::set<const SubroutineSymbol *> entered;
};

// Follow one level-sensitive process from its event control. An input that was
// read before the process waits is not read again until the next event, and the
// event control does not watch it meanwhile (IEEE 1800-2023 9.4.2, 9.4.5).
struct HeldReads {
    const Report &report;
    AdviceList result;
    bool implicit = false;
    std::set<const Symbol *> listed;  // signals of an explicit list
    std::set<const Symbol *> written; // targets of the process itself
    using Seen = std::map<const Symbol *, const Expression *>;

    // The order of reads and waits in the process. Source locations do not give
    // it, since a macro has locations of its own.
    std::map<const void *, size_t> order;
    size_t place(const void *item) { return order.try_emplace(item, order.size()).first->second; }

    struct Reads : ASTVisitor<Reads, VisitFlags::AllGood> {
        HeldReads &owner;
        Seen &seen;
        Reads(HeldReads &owner, Seen &seen) : owner(owner), seen(seen) {}
        void target(const Expression &expr) {
            if (auto select = expr.as_if<ElementSelectExpression>()) {
                target(select->value());
                select->selector().visit(*this);
            } else if (auto part = expr.as_if<RangeSelectExpression>()) {
                target(part->value());
                part->left().visit(*this);
                part->right().visit(*this);
            } else if (auto join = expr.as_if<ConcatenationExpression>())
                for (auto item : join->operands())
                    target(*item);
        }
        void handle(const AssignmentExpression &expr) {
            expr.right().visit(*this);
            target(expr.left());
        }
        void handle(const CallExpression &call) { visitEvaluated(call, *this); }
        void handle(const NamedValueExpression &expr) {
            auto &symbol = expr.symbol;
            if ((symbol.kind == SymbolKind::Variable || symbol.kind == SymbolKind::Net) &&
                inModule(symbol) && !owner.written.contains(&symbol) &&
                (owner.implicit || owner.listed.contains(&symbol))) {
                seen.try_emplace(&symbol, &expr);
                auto &latest = owner.last[&symbol];
                latest = std::max(latest, owner.place(&expr));
            }
        }
        // A name in the wait itself does not give the result a new value.
        void handle(const TimedStatement &stmt) {
            stmt.timing.visit(*this);
            owner.place(&stmt);
            stmt.stmt.visit(*this);
        }
        void handle(const WaitStatement &stmt) {
            stmt.cond.visit(*this);
            owner.place(&stmt);
            stmt.stmt.visit(*this);
        }
    };

    // The last place that reads each signal. A signal read again after the wait
    // gives its new value there.
    std::map<const Symbol *, size_t> last;

    // The statement is null for a delay inside an assignment, which has already
    // taken the value that it will assign.
    void stop(SourceRange site, const Seen &seen, const Statement *stmt) {
        if (!result.empty())
            return;
        auto first = seen.end();
        for (auto it = seen.begin(); it != seen.end(); ++it) {
            if (stmt && place(stmt) < last[it->first])
                continue;
            if (first == seen.end() || place(it->second) < place(first->second))
                first = it;
        }
        if (first == seen.end())
            return;
        auto &[signal, read] = *first;
        result.push_back(
            {"KL-RTL-064",
             site.start(),
             report.local("The process reads an input and then waits here. A change of the input "
                          "during this wait starts no new evaluation. Use a nonblocking assignment "
                          "with the delay or a delayed continuous assignment.",
                          "入力を読んだ後、ここで待ちます。待っている間に入力が変わっても再計算は"
                          "始まりません。遅延付きのノンブロッキング代入か連続代入を"
                          "検討してください。"),
             {{"signal", signal->name}, {"form", stmt ? "statement" : "assignment"}},
             {{read->sourceRange.start(),
               report.local("input read before the wait", "待つ前に読む入力")}},
             site.end()});
    }

    void expression(const Expression &expr, Seen &seen) {
        Reads reads(*this, seen);
        expr.visit(reads);
        auto assign = expr.as_if<AssignmentExpression>();
        if (assign && assign->timingControl && assign->isBlocking() &&
            waits(*assign->timingControl))
            stop(assign->timingControl->sourceRange, seen, nullptr);
    }

    void statement(const Statement &stmt, Seen &seen) {
        if (!result.empty())
            return;
        auto arm = [&](const Statement &body, const Seen &before) {
            auto own = before;
            statement(body, own);
            seen.merge(own);
        };
        // A second pass finds a wait that follows a read of the previous round.
        auto loop = [&](const Statement &body) {
            statement(body, seen);
            statement(body, seen);
        };
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                statement(*item, seen);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                statement(block->body, seen);
        } else if (auto s = stmt.as_if<TimedStatement>()) {
            if (waits(s->timing))
                stop(s->timing.sourceRange, seen, s);
            statement(s->stmt, seen);
        } else if (auto s = stmt.as_if<WaitStatement>()) {
            stop(s->cond.sourceRange, seen, s);
            statement(s->stmt, seen);
        } else if (auto s = stmt.as_if<ExpressionStatement>()) {
            expression(s->expr, seen);
        } else if (auto s = stmt.as_if<ConditionalStatement>()) {
            for (auto &condition : s->conditions)
                expression(*condition.expr, seen);
            const auto before = seen;
            arm(s->ifTrue, before);
            if (s->ifFalse)
                arm(*s->ifFalse, before);
        } else if (auto s = stmt.as_if<CaseStatement>()) {
            expression(s->expr, seen);
            for (auto &item : s->items)
                for (auto expr : item.expressions)
                    expression(*expr, seen);
            const auto before = seen;
            for (auto &item : s->items)
                arm(*item.stmt, before);
            if (s->defaultCase)
                arm(*s->defaultCase, before);
        } else if (auto s = stmt.as_if<ForLoopStatement>())
            loop(s->body);
        else if (auto s = stmt.as_if<RepeatLoopStatement>())
            loop(s->body);
        else if (auto s = stmt.as_if<ForeachLoopStatement>())
            loop(s->body);
    }
};

// Level-sensitive lists only. An edge means that the process samples on purpose.
bool levels(const TimingControl &timing, HeldReads &held) {
    if (timing.kind == TimingControlKind::ImplicitEvent)
        return held.implicit = true;
    if (auto list = timing.as_if<EventListControl>()) {
        for (auto item : list->events)
            if (!levels(*item, held))
                return false;
        return true;
    }
    auto event = timing.as_if<SignalEventControl>();
    if (!event || event->edge != EdgeKind::None || event->iffCondition ||
        event->expr.type->isEvent())
        return false;
    event->expr.visitSymbolReferences(
        [&](const Expression &, const Symbol &symbol) { held.listed.insert(&symbol); });
    return true;
}

struct Targets : ASTVisitor<Targets, VisitFlags::AllGood> {
    std::set<const Symbol *> &written;
    explicit Targets(std::set<const Symbol *> &written) : written(written) {}
    void target(const Expression &expr) {
        expr.visitSymbolReferences(
            [&](const Expression &, const Symbol &symbol) { written.insert(&symbol); });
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
};
} // namespace

bool suspends(const Statement &stmt) {
    Suspends visitor;
    stmt.visit(visitor);
    return visitor.found;
}

AdviceList inspectHeldDelay(const ProceduralBlockSymbol &block, const Report &report) {
    if (block.procedureKind != ProceduralBlockKind::Always)
        return {};
    auto timed = block.getBody().as_if<TimedStatement>();
    HeldReads held{report, {}, false, {}, {}, {}, {}};
    if (!timed || !levels(timed->timing, held))
        return {};
    Targets targets(held.written);
    timed->stmt.visit(targets);
    HeldReads::Seen seen, all;
    HeldReads::Reads reads(held, all);
    timed->stmt.visit(reads);
    held.statement(timed->stmt, seen);
    return std::move(held.result);
}

namespace {
// Loops of always @* processes that count with a module-level variable.
struct SharedLoops : ModuleVisitor<SharedLoops> {
    using ModuleVisitor::handle;
    struct Use {
        const ProceduralBlockSymbol *process;
        SourceRange site;
    };
    std::map<const Symbol *, std::vector<Use>> uses;
    const ProceduralBlockSymbol *process = nullptr;

    void handle(const ProceduralBlockSymbol &block) {
        auto timed = block.getBody().as_if<TimedStatement>();
        if (block.procedureKind != ProceduralBlockKind::Always || !timed ||
            timed->timing.kind != TimingControlKind::ImplicitEvent)
            return;
        process = &block;
        visitDefault(block);
        process = nullptr;
    }
    void handle(const ForLoopStatement &loop) {
        if (process) {
            for (auto init : loop.initializers) {
                auto assign = init->as_if<AssignmentExpression>();
                auto index = assign ? wholeSignal(assign->left()) : nullptr;
                if (!index || !inModule(*index))
                    continue;
                auto &list = uses[index];
                if (list.empty() || list.back().process != process)
                    list.push_back({process, init->sourceRange});
            }
        }
        visitDefault(loop);
    }
};
} // namespace

// IEEE 1800-2023 9.4.2.2. always @* is sensitive to every variable that it
// reads, including a loop variable of the module. Two such processes wake each
// other with every loop.
AdviceList inspectSharedIndex(const InstanceBodySymbol &body, const Report &report) {
    SharedLoops loops;
    body.visit(loops);
    AdviceList result;
    for (auto &[index, uses] : loops.uses) {
        if (uses.size() < 2)
            continue;
        auto &second = uses[1];
        result.push_back(
            {"KL-RTL-065",
             second.site.start(),
             report.local("Several always @* processes count with this variable. Each loop changes "
                          "it and can start the other process again. Declare the variable in the "
                          "loop.",
                          "このループ変数を複数の always @* が共有しています。一方のループが変数を"
                          "変えるたびに、もう一方が再び起動することがあります。"
                          "ループの中で宣言してください。"),
             {{"variable", index->name}, {"processes", uses.size()}},
             {{uses[0].site.start(), report.local("other loop", "もう一方のループ")},
              {index->location, report.local("shared declaration", "共有している宣言")}},
             second.site.end()});
    }
    return result;
}
} // namespace kl
