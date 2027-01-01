// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// A break leaves only the innermost loop. A return or disable may leave all.
struct Exits : ASTVisitor<Exits, VisitFlags::Statements> {
    bool found = false;
    int depth;
    explicit Exits(int nested) : depth(nested) {}
    void handle(const BreakStatement &) { found |= depth == 0; }
    void handle(const ReturnStatement &) { found = true; }
    void handle(const DisableStatement &) { found = true; }
    template <typename T> void loop(const T &stmt) {
        ++depth;
        visitDefault(stmt);
        --depth;
    }
    void handle(const ForLoopStatement &s) { loop(s); }
    void handle(const ForeachLoopStatement &s) { loop(s); }
    void handle(const RepeatLoopStatement &s) { loop(s); }
    void handle(const WhileLoopStatement &s) { loop(s); }
    void handle(const DoWhileLoopStatement &s) { loop(s); }
    void handle(const ForeverLoopStatement &s) { loop(s); }
};

bool mayExit(const Statement &stmt, int nested = 0) {
    Exits exits(nested);
    stmt.visit(exits);
    return exits.found;
}

// Resolve q, this.q and object.q to symbols. Keep selected elements distinct
// from the array that holds them.
std::optional<std::vector<const Symbol *>> arrayPath(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    if (auto member = value.as_if<MemberAccessExpression>()) {
        auto path = arrayPath(member->value());
        if (path)
            path->push_back(&member->member);
        return path;
    }
    if (value.kind != ExpressionKind::NamedValue)
        return {};
    auto symbol = value.getSymbolReference();
    if (!symbol)
        return {};
    return symbol->name == "this" ? std::vector<const Symbol *>{}
                                  : std::vector<const Symbol *>{symbol};
}

// IEEE 1800-2023 12.7.3. Stay silent if any statement after the resize could
// leave the loop, as in the usual find, delete and break sequence.
struct Resizes : ASTVisitor<Resizes, VisitFlags::Statements | VisitFlags::Expressions> {
    const ForeachLoopStatement &loop;
    const std::vector<const Symbol *> &array;
    const Report &report;
    AdviceList result;
    bool exits = false;
    int nested = 0;

    Resizes(const ForeachLoopStatement &loop, const std::vector<const Symbol *> &array,
            const Report &report)
        : loop(loop), array(array), report(report) {}

    void handle(const StatementList &list) {
        const bool saved = exits;
        for (size_t i = 0; i < list.list.size(); ++i) {
            exits = saved;
            for (size_t j = i + 1; j < list.list.size() && !exits; ++j)
                exits = mayExit(*list.list[j], nested);
            list.list[i]->visit(*this);
        }
        exits = saved;
    }
    void handle(const ConditionalStatement &stmt) {
        const bool saved = exits;
        exits |= mayExit(stmt.ifTrue, nested) || (stmt.ifFalse && mayExit(*stmt.ifFalse, nested));
        stmt.visitExprs(*this);
        exits = saved;
        stmt.visitStmts(*this);
    }
    template <typename T> void inner(const T &stmt) {
        ++nested;
        visitDefault(stmt);
        --nested;
    }
    void handle(const ForLoopStatement &s) { inner(s); }
    void handle(const ForeachLoopStatement &s) { inner(s); }
    void handle(const RepeatLoopStatement &s) { inner(s); }
    void handle(const WhileLoopStatement &s) { inner(s); }
    void handle(const DoWhileLoopStatement &s) { inner(s); }
    void handle(const ForeverLoopStatement &s) { inner(s); }
    // A forked process may run after this loop has finished.
    void handle(const BlockStatement &block) {
        if (block.blockKind == StatementBlockKind::Sequential)
            visitDefault(block);
    }

    void handle(const CallExpression &call) {
        visitDefault(call);
        if (exits || !call.isSystemCall() || call.arguments().empty())
            return;
        auto name = call.getSubroutineName();
        if (name != "delete" && name != "insert" && name != "push_back" && name != "push_front" &&
            name != "pop_back" && name != "pop_front")
            return;
        if (arrayPath(*call.arguments()[0]) != array)
            return;
        auto site = invocationRange(call);
        result.push_back(
            {"KL-TB-026",
             site.start(),
             report.local("This call changes the size of the array that foreach is visiting. "
                          "The result is undefined. Collect the changes and apply them afterwards.",
                          "foreach で走査中の配列の要素数を変えています。結果は未定義です。"
                          "変更する要素を記録し、走査後にまとめて反映してください。"),
             {{"array", array.back()->name}, {"method", name}},
             {{loop.sourceRange.start(), report.local("foreach loop", "foreach ループ")}},
             site.end()});
    }
};

const Symbol *handleName(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    auto symbol = value.kind == ExpressionKind::NamedValue && value.type->isClass()
                      ? value.getSymbolReference()
                      : nullptr;
    return symbol && symbol->kind == SymbolKind::Variable ? symbol : nullptr;
}

bool isMailbox(const SubroutineSymbol &method) {
    auto owner =
        method.getParentScope() ? method.getParentScope()->asSymbol().as_if<ClassType>() : nullptr;
    auto pkg = owner ? owner->getParentScope() : nullptr;
    return owner && owner->name == "mailbox" && pkg && pkg->asSymbol().name == "std";
}

// Look for one handle that is randomized and stored by every iteration. Any
// other use of the handle, a time control or an early exit leaves it open
// whether the consumer has finished with the previous transaction.
struct Reuse : ASTVisitor<Reuse, VisitFlags::Statements | VisitFlags::Expressions> {
    const Symbol &handle_;
    bool open = false;
    const CallExpression *randomize = nullptr;
    struct Store {
        const CallExpression *call;
        std::string container;
    };
    std::vector<Store> stores;
    explicit Reuse(const Symbol &symbol) : handle_(symbol) {}

    bool is(const Expression &expr) const { return handleName(expr) == &handle_; }
    void handle(const NamedValueExpression &expr) { open |= &expr.symbol == &handle_; }
    void handle(const MemberAccessExpression &expr) {
        if (!is(expr.value()))
            visitDefault(expr);
    }
    void handle(const TimedStatement &) { open = true; }
    void handle(const WaitStatement &) { open = true; }
    void handle(const WaitForkStatement &) { open = true; }
    void handle(const WaitOrderStatement &) { open = true; }
    void handle(const BlockStatement &block) {
        if (block.blockKind != StatementBlockKind::Sequential)
            open = true;
        else
            visitDefault(block);
    }
    void handle(const AssignmentExpression &expr) {
        open |= expr.timingControl != nullptr;
        visitDefault(expr);
    }

    void handle(const CallExpression &call) {
        auto args = call.arguments();
        auto name = call.getSubroutineName();
        auto container = [](const Expression &expr) {
            auto symbol = expr.unwrapImplicitConversions().getSymbolReference();
            return symbol ? std::string(symbol->name) : std::string();
        };
        if (call.isSystemCall()) {
            if (name == "randomize" && !args.empty() && is(*args[0])) {
                randomize = &call;
                return;
            }
            if ((name == "push_back" || name == "push_front") && args.size() == 2 && is(*args[1])) {
                args[0]->visit(*this);
                stores.push_back({&call, container(*args[0])});
                return;
            }
            if (name == "$display" || name == "$write" || name == "$info")
                return;
            visitDefault(call);
            return;
        }
        auto &method = *std::get<const SubroutineSymbol *>(call.subroutine);
        if (isMailbox(method) && (name == "put" || name == "try_put") && args.size() == 1 &&
            call.thisClass() && is(*args[0])) {
            call.thisClass()->visit(*this);
            stores.push_back({&call, container(*call.thisClass())});
            return;
        }
        // A task can wait for the consumer. A function can only read the object.
        open |= method.subroutineKind == SubroutineKind::Task;
        if (call.thisClass() && !is(*call.thisClass()))
            call.thisClass()->visit(*this);
        for (auto arg : args)
            arg->visit(*this);
    }
};

struct Assigned : ASTVisitor<Assigned, VisitFlags::Statements | VisitFlags::Expressions> {
    std::set<const Symbol *> handles;
    void handle(const AssignmentExpression &expr) {
        if (auto symbol = handleName(expr.left()))
            handles.insert(symbol);
        visitDefault(expr);
    }
};

// Follow one process in source order and remember handles that hold a fresh
// object. Leaving a branch or loop forgets those it may have replaced.
struct Objects {
    const Report &report;
    AdviceList &result;
    using Fresh = std::map<const Symbol *, SourceLocation>;

    void loop(const Statement &body, const Fresh &fresh) {
        if (mayExit(body))
            return;
        for (auto &[symbol, created] : fresh) {
            Reuse uses(*symbol);
            body.visit(uses);
            if (uses.open || !uses.randomize)
                continue;
            for (auto &store : uses.stores) {
                auto site = invocationRange(*store.call);
                result.push_back(
                    {"KL-TB-028",
                     site.start(),
                     report.local("Every iteration stores the same object. Later randomization "
                                  "also changes the entries already stored. Construct or copy "
                                  "an object for each entry.",
                                  "毎回同じオブジェクトを格納しています。後の乱数生成で格納済みの"
                                  "内容も変わります。要素ごとに生成または複製してください。"),
                     {{"handle", symbol->name},
                      {"container", store.container},
                      {"method", store.call->getSubroutineName()}},
                     {{created, report.local("single construction", "1 回だけの生成")},
                      {uses.randomize->sourceRange.start(),
                       report.local("randomization", "乱数生成")}},
                     site.end()});
            }
        }
    }

    void nested(const Statement &stmt, Fresh &fresh) {
        auto inside = fresh;
        scan(stmt, inside);
    }

    void scan(const Statement &stmt, Fresh &fresh) {
        auto create = [&](const Symbol *symbol, const Expression *value) {
            if (!symbol)
                return;
            fresh.erase(symbol);
            if (value && value->unwrapImplicitConversions().kind == ExpressionKind::NewClass)
                fresh.emplace(symbol, value->sourceRange.start());
        };
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                scan(*item, fresh);
            return;
        }
        if (auto block = stmt.as_if<BlockStatement>();
            block && block->blockKind == StatementBlockKind::Sequential) {
            scan(block->body, fresh);
            return;
        }
        if (auto decl = stmt.as_if<VariableDeclStatement>()) {
            if (decl->symbol.getType().isClass())
                create(&decl->symbol, decl->symbol.getInitializer());
            return;
        }
        if (auto line = stmt.as_if<ExpressionStatement>()) {
            auto assign = line->expr.as_if<AssignmentExpression>();
            if (assign && assign->isBlocking() && !assign->timingControl) {
                create(handleName(assign->left()), &assign->right());
                return;
            }
        }
        // Inspect a loop with the objects that exist on entry, then its children.
        auto body = [&](const Statement &inner) {
            loop(inner, fresh);
            nested(inner, fresh);
        };
        if (auto s = stmt.as_if<RepeatLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<ForLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<ForeachLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<WhileLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<DoWhileLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<ForeverLoopStatement>())
            body(s->body);
        else if (auto s = stmt.as_if<TimedStatement>()) {
            scan(s->stmt, fresh);
            return;
        } else if (auto s = stmt.as_if<BlockStatement>())
            nested(s->body, fresh);
        else if (auto s = stmt.as_if<ConditionalStatement>()) {
            nested(s->ifTrue, fresh);
            if (s->ifFalse)
                nested(*s->ifFalse, fresh);
        } else if (auto s = stmt.as_if<CaseStatement>()) {
            for (auto &item : s->items)
                nested(*item.stmt, fresh);
            if (s->defaultCase)
                nested(*s->defaultCase, fresh);
        }
        Assigned assigned;
        stmt.visit(assigned);
        for (auto symbol : assigned.handles)
            fresh.erase(symbol);
    }
};
} // namespace

AdviceList inspectForeachResize(const ForeachLoopStatement &loop, const Report &report) {
    auto array = arrayPath(loop.arrayRef);
    if (!array || array->empty() || loop.loopDims.empty() || loop.loopDims.front().range)
        return {};
    Resizes scan(loop, *array, report);
    loop.body.visit(scan);
    return std::move(scan.result);
}

AdviceList inspectHandleReuse(const Statement &process, const Report &report) {
    AdviceList result;
    Objects::Fresh fresh;
    Objects{report, result}.scan(process, fresh);
    return result;
}
} // namespace kl
