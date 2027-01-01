// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
bool endsSimulation(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto call = line ? line->expr.as_if<CallExpression>() : nullptr;
    if (!call || !call->isSystemCall())
        return false;
    auto name = call->getSubroutineName();
    return name == "$finish" || name == "$fatal" || name == "$stop";
}

// A block's own range covers its statements. Point at the fork keyword.
SourceLocation forkSite(const BlockStatement &block) {
    return block.syntax ? block.syntax->sourceRange().start() : block.sourceRange.start();
}

// IEEE 1800-2023 9.6.3. disable fork ends every active descendant of the
// calling process, not just the latest fork. Track the children of one process
// and start again inside each fork branch, which is a process of its own.
struct Forks {
    const Report &report;
    AdviceList &result;
    struct Children {
        const BlockStatement *background = nullptr; // join_none before the race
        const BlockStatement *race = nullptr;       // join_any with a background
    };

    void branch(const Statement &body) {
        Children own;
        scan(body, own, nullptr);
    }

    void disable(const DisableForkStatement &stmt, Children &children, const Statement *next) {
        if (children.race && !(next && endsSimulation(*next))) {
            auto site = stmt.sourceRange;
            result.push_back(
                {"KL-TB-027",
                 site.start(),
                 report.local("disable fork also ends the process started earlier with join_none. "
                              "Wrap the join_any race in its own fork...join to limit the scope.",
                              "disable fork は先に join_none で起動した処理も終了させます。"
                              "join_any の部分を別の fork...join で囲むと範囲を限定できます。"),
                 {{"background", "join_none"}, {"race", "join_any"}},
                 {{forkSite(*children.background),
                   report.local("background process", "先に起動した処理")},
                  {forkSite(*children.race), report.local("race to be ended", "終了させたい競争")}},
                 site.end()});
        }
        children = {};
    }

    // A child started in a branch or loop may not exist afterwards. Keep only
    // what held on entry, and nothing if the children may have been ended.
    void nested(const Statement &stmt, Children &children) {
        struct Ends : ASTVisitor<Ends, VisitFlags::Statements> {
            bool found = false;
            void handle(const DisableForkStatement &) { found = true; }
            void handle(const WaitForkStatement &) { found = true; }
            void handle(const BlockStatement &block) {
                if (block.blockKind == StatementBlockKind::Sequential)
                    visitDefault(block);
            }
        } ends;
        auto inside = children;
        scan(stmt, inside, nullptr);
        stmt.visit(ends);
        if (ends.found)
            children = {};
    }

    void scan(const Statement &stmt, Children &children, const Statement *next) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (size_t i = 0; i < list->list.size(); ++i)
                scan(*list->list[i], children,
                     i + 1 < list->list.size() ? list->list[i + 1] : next);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential) {
                scan(block->body, children, next);
                return;
            }
            if (auto list = block->body.as_if<StatementList>())
                for (auto item : list->list)
                    branch(*item);
            else
                branch(block->body);
            if (block->blockKind == StatementBlockKind::JoinNone && !children.race)
                children.background = block;
            else if (block->blockKind == StatementBlockKind::JoinAny && children.background)
                children.race = block;
        } else if (auto s = stmt.as_if<DisableForkStatement>())
            disable(*s, children, next);
        else if (stmt.kind == StatementKind::WaitFork)
            children = {};
        else if (auto s = stmt.as_if<TimedStatement>())
            scan(s->stmt, children, next);
        else if (auto s = stmt.as_if<ConditionalStatement>()) {
            auto before = children;
            nested(s->ifTrue, children);
            if (s->ifFalse) {
                auto other = before;
                nested(*s->ifFalse, other);
                if (!other.background)
                    children = {};
            }
        } else if (auto s = stmt.as_if<CaseStatement>()) {
            const auto before = children;
            auto arm = [&](const Statement &body) {
                auto own = before;
                nested(body, own);
                if (!own.background)
                    children = {};
            };
            for (auto &item : s->items)
                arm(*item.stmt);
            if (s->defaultCase)
                arm(*s->defaultCase);
        } else if (auto s = stmt.as_if<RepeatLoopStatement>())
            nested(s->body, children);
        else if (auto s = stmt.as_if<ForLoopStatement>())
            nested(s->body, children);
        else if (auto s = stmt.as_if<ForeachLoopStatement>())
            nested(s->body, children);
        else if (auto s = stmt.as_if<WhileLoopStatement>())
            nested(s->body, children);
        else if (auto s = stmt.as_if<DoWhileLoopStatement>())
            nested(s->body, children);
        else if (auto s = stmt.as_if<ForeverLoopStatement>())
            nested(s->body, children);
    }
};
} // namespace

AdviceList inspectDisableFork(const Statement &process, const Report &report) {
    AdviceList result;
    Forks::Children children;
    Forks{report, result}.scan(process, children, nullptr);
    return result;
}
} // namespace kl
