// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ImmediateAssertionStatement;
}

namespace kl {
AdviceList inspectOnehot(const slang::ast::ConcurrentAssertionStatement &stmt,
                         const Report &report);
AdviceList inspectImmediate(const slang::ast::ImmediateAssertionStatement &stmt,
                            const Report &report);
AdviceList inspectProcessInit(const slang::ast::VariableSymbol &var, const Report &report);
} // namespace kl
