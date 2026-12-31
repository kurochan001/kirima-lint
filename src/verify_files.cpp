// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "verification.h"
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// IEEE 1800-2023 21.3.1. Both the one-argument MCD and the two-argument
// descriptor are zero on failure. Only track the actual descriptor argument.
const Symbol *variable(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    if (v.kind == ExpressionKind::NamedValue)
        return v.getSymbolReference();
    if (auto m = v.as_if<MemberAccessExpression>(); m && m->value().isThisHandle())
        return &m->member;
    return nullptr;
}

const Symbol *descriptor(const CallExpression &call) {
    auto args = call.arguments();
    auto name = call.getSubroutineName();
    if (name == "$fgets" || name == "$fread")
        return args.size() >= 2 ? variable(*args[1]) : nullptr;
    if (name == "$fdisplay" || name == "$fdisplayb" || name == "$fdisplayo" ||
        name == "$fdisplayh" || name == "$fwrite" || name == "$fwriteb" || name == "$fwriteo" ||
        name == "$fwriteh" || name == "$fstrobe" || name == "$fmonitor" || name == "$fscanf" ||
        name == "$fgetc" || name == "$feof" || name == "$fseek" || name == "$ftell" ||
        name == "$rewind")
        return args.empty() ? nullptr : variable(*args[0]);
    return nullptr;
}

using Open = std::map<const Symbol *, const CallExpression *>;
struct Uses : ASTVisitor<Uses, VisitFlags::Expressions> {
    Open &open;
    explicit Uses(Open &open) : open(open) {}
    void handle(const CallExpression &call) {
        // A helper can validate or replace a descriptor via its enclosing scope.
        if (!call.isSystemCall())
            open.clear();
        else
            visitDefault(call);
    }
    void handle(const NamedValueExpression &expr) { open.erase(&expr.symbol); }
    void handle(const MemberAccessExpression &expr) {
        open.erase(variable(expr));
        visitDefault(expr);
    }
};

// Stop tracking at intervening references (including validation, reassignment
// and passing the descriptor to a helper) or changes of control flow.
struct FileCheck : ASTVisitor<FileCheck, VisitFlags::Statements> {
    const Report &report;
    AdviceList findings;
    // Several callbacks may use the same descriptor opened by the constructor.
    std::set<const CallExpression *> reported;
    explicit FileCheck(const Report &report) : report(report) {}

    void step(const Statement &stmt, Open &open, bool inherited) {
        auto line = stmt.as_if<ExpressionStatement>();
        auto decl = stmt.as_if<VariableDeclStatement>();
        auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
        if (!expr) {
            if (!decl) {
                open.clear();
                if (!inherited)
                    stmt.visit(*this);
            }
            return;
        }
        auto rhs = expr;
        const Symbol *target = decl ? &decl->symbol : nullptr;
        if (auto a = expr->as_if<AssignmentExpression>();
            a && a->isBlocking() && !a->isCompound() && !a->timingControl) {
            rhs = &a->right();
            target = variable(a->left());
        }
        auto call = rhs->unwrapImplicitConversions().as_if<CallExpression>();
        if (call && !call->isSystemCall())
            call = nullptr;
        if (!open.empty()) {
            if (call) {
                auto var = descriptor(*call);
                if (auto it = open.find(var);
                    it != open.end() && reported.insert(it->second).second) {
                    auto site = invocationRange(*it->second);
                    findings.push_back(
                        {"KL-TB-022",
                         site.start(),
                         report.local(
                             "The file handle is used without checking whether $fopen succeeded. "
                             "Check for zero before the first file operation.",
                             "$fopen の成否を確認する前にファイルを使用しています。"
                             "最初の入出力の前に戻り値が 0 でないことを確認してください。"),
                         {{"variable", var->name}, {"consumer", call->getSubroutineName()}},
                         {{call->sourceRange.start(),
                           report.local("first file operation", "最初のファイル操作")}},
                         site.end()});
                    open.erase(it);
                }
            }
            Uses uses(open);
            expr->visit(uses);
        }
        if (!inherited && target && call && call->getSubroutineName() == "$fopen")
            open[target] = call;
    }

    void handle(const BlockStatement &block) {
        if (block.blockKind == StatementBlockKind::Sequential)
            visitDefault(block);
        else if (auto list = block.body.as_if<StatementList>())
            for (auto stmt : list->list)
                stmt->visit(*this);
    }
    void handle(const StatementList &list) {
        Open open;
        for (auto stmt : list.list)
            step(*stmt, open, false);
    }

    Open run(const Statement &stmt, Open open = {}) {
        auto &body = sequenceBody(stmt);
        const bool inherited = !open.empty();
        if (auto list = body.as_if<StatementList>()) {
            for (auto item : list->list) {
                step(*item, open, inherited);
                if (inherited && open.empty())
                    break;
            }
        } else
            step(body, open, inherited);
        return open;
    }
};
} // namespace

AdviceList inspectVerificationTb(const ProceduralBlockSymbol &block, const Report &report) {
    FileCheck check(report);
    check.run(block.getBody());
    return std::move(check.findings);
}

AdviceList inspectVerificationTb(const SubroutineSymbol &method, const Report &report) {
    FileCheck check(report);
    auto open = check.run(method.getBody());
    // A recorder commonly opens a class field in new() and first writes it in
    // a callback. Inspect only straight-line uses of those same instance fields.
    if (open.empty() || !method.flags.has(MethodFlags::Constructor) || !method.getParentScope())
        return std::move(check.findings);
    auto cls = method.getParentScope()->asSymbol().as_if<ClassType>();
    if (!cls)
        return std::move(check.findings);
    std::erase_if(open, [&](const auto &entry) {
        auto field = entry.first->template as_if<ClassPropertySymbol>();
        return !field || field->getParentScope() != cls ||
               field->lifetime == VariableLifetime::Static;
    });
    if (!open.empty()) {
        for (auto &other : cls->membersOfType<SubroutineSymbol>()) {
            if (&method != &other && !other.flags.has(MethodFlags::Static))
                check.run(other.getBody(), open);
        }
    }
    return std::move(check.findings);
}
} // namespace kl
