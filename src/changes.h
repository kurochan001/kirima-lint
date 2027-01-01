// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include <set>
#include <slang/ast/ASTVisitor.h>

namespace kl {
using Variables = std::set<const slang::ast::Symbol *>;

// Collect the variables a statement can change, including through the
// subroutines it calls. A delay lets another process change them as well.
struct Changes : slang::ast::ASTVisitor<Changes, slang::ast::VisitFlags::AllGood> {
    Variables written;
    std::set<const slang::ast::SubroutineSymbol *> visited;
    bool suspends = false, leaves = false, nested = false;

    void target(const slang::ast::Expression &expr) {
        if (auto symbol = expr.getSymbolReference())
            written.insert(symbol);
        else
            expr.visitSymbolReferences(
                [&](const slang::ast::Expression &, const slang::ast::Symbol &symbol) {
                    written.insert(&symbol);
                });
    }
    void handle(const slang::ast::AssignmentExpression &expr) {
        suspends |= expr.timingControl != nullptr;
        target(expr.left());
        visitDefault(expr);
    }
    void handle(const slang::ast::UnaryExpression &expr) {
        if (slang::ast::OpInfo::isLValue(expr.op))
            target(expr.operand());
        visitDefault(expr);
    }
    void handle(const slang::ast::CallExpression &call) {
        if (auto routine = std::get_if<const slang::ast::SubroutineSymbol *>(&call.subroutine)) {
            auto formals = (*routine)->getArguments();
            for (size_t i = 0; i < formals.size(); ++i)
                if (formals[i]->direction == slang::ast::ArgumentDirection::Ref)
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
    void handle(const slang::ast::TimedStatement &) { suspends = true; }
    void handle(const slang::ast::WaitStatement &) { suspends = true; }
    void handle(const slang::ast::WaitForkStatement &) { suspends = true; }
    void handle(const slang::ast::WaitOrderStatement &) { suspends = true; }
    template <typename T>
        requires(slang::IsAnyOf<T, slang::ast::ForLoopStatement, slang::ast::ForeachLoopStatement,
                                slang::ast::WhileLoopStatement, slang::ast::DoWhileLoopStatement,
                                slang::ast::RepeatLoopStatement, slang::ast::ForeverLoopStatement>)
    void handle(const T &loop) {
        const bool saved = std::exchange(nested, true);
        visitDefault(loop);
        nested = saved;
    }
    void handle(const slang::ast::BreakStatement &) { leaves |= !nested; }
    void handle(const slang::ast::DisableStatement &) { leaves = true; }
    void handle(const slang::ast::ReturnStatement &) { leaves = true; }
};
} // namespace kl
