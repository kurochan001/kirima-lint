// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include <slang/ast/SystemSubroutine.h>
#include <slang/ast/expressions/CallExpression.h>

namespace kl {
// IEEE 1800-2023 20.6.2. $bits and similar queries use only the type of
// their argument, so a signal named there is not read.
template <typename Visitor>
void visitEvaluated(const slang::ast::CallExpression &call, Visitor &visitor) {
    call.visitExprsNoArgs(visitor);
    auto system = std::get_if<slang::ast::CallExpression::SystemCallInfo>(&call.subroutine);
    size_t index = 0;
    for (auto arg : call.arguments())
        if (!system || !system->subroutine->isArgUnevaluated(index++))
            arg->visit(visitor);
}
} // namespace kl
