// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include "optional.h"

namespace slang::ast {
class DistExpression;
}

namespace kl {
AdviceList inspectArrayAndCarry(const slang::ast::AssignmentExpression &expr, const Report &report);
AdviceList inspectDist(const slang::ast::DistExpression &expr, const Report &report);
AdviceList inspectConstraintSum(const slang::ast::BinaryExpression &expr, const Report &report);
} // namespace kl
