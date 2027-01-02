// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class CaseStatement;
class InsideExpression;
class Scope;
class Type;
} // namespace slang::ast

namespace kl {
// The scope only supplies the compilation. Evaluation does not change the design.
AdviceList inspectWidenedNot(const slang::ast::BinaryExpression &expr,
                             const slang::ast::Scope &scope, const Report &report);
// Constant arithmetic above the operands is checked as one value. The set holds the parts of
// expressions that were already checked. The target is the type that the result converts to.
AdviceList inspectConstantOverflow(const slang::ast::BinaryExpression &expr,
                                   const slang::ast::Type *target, const slang::ast::Scope &scope,
                                   std::set<const slang::ast::Expression *> &checked,
                                   const Report &report);
std::optional<bool> constantCondition(const slang::ast::Expression &expr,
                                      const slang::ast::Scope &scope);
AdviceList inspectUnknownMembers(const slang::ast::InsideExpression &expr,
                                 const slang::ast::Scope &scope, const Report &report);
AdviceList inspectUnknownMembers(const slang::ast::CaseStatement &stmt,
                                 const slang::ast::Scope &scope, const Report &report);
} // namespace kl
