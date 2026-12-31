// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace kl {
AdviceList inspectTraversal(const slang::ast::Expression &condition, const Report &report);
AdviceList inspectReduction(const slang::ast::Expression &expr, uint32_t contextWidth,
                            bool constraint, const Report &report);
} // namespace kl
