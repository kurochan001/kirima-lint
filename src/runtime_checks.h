// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ForeachLoopStatement;
} // namespace slang::ast

namespace kl {
// The constant reset branch and the asynchronous edge agree on one polarity.
struct AsyncReset {
    const slang::ast::Symbol *signal;
    slang::SourceLocation site;
    bool activeLow;
};
std::optional<AsyncReset> asyncReset(const slang::ast::ProceduralBlockSymbol &proc,
                                     const slang::ast::InstanceBodySymbol &body);
// The same for a synchronous reset, which only its name tells from other guards.
std::optional<AsyncReset> clockedReset(const slang::ast::ProceduralBlockSymbol &proc,
                                       const slang::ast::InstanceBodySymbol &body);
AdviceList inspectResetPolarity(const slang::ast::InstanceBodySymbol &body, const Report &report);

AdviceList inspectForeachResize(const slang::ast::ForeachLoopStatement &loop, const Report &report);
// Both follow a single process from its first statement.
AdviceList inspectDisableFork(const slang::ast::Statement &process, const Report &report);
AdviceList inspectHandleReuse(const slang::ast::Statement &process, const Report &report);

AdviceList inspectRandomModulo(const slang::ast::BinaryExpression &expr, uint64_t keptBits,
                               const Report &report);
AdviceList inspectSampling(const slang::ast::RootSymbol &root, const Report &report);
} // namespace kl
