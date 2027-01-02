// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>

namespace slang::ast {
class NewClassExpression;
}

namespace kl {
// Only dispatch to the class-specific checks after binding the method in uvm_pkg.
std::optional<Advice> inspectUvmCall(const slang::ast::CallExpression &call, const Report &report);
std::optional<Advice> inspectUvmValues(const slang::ast::CallExpression &call,
                                       const slang::ast::SubroutineSymbol &method,
                                       const slang::ast::ClassType &owner, const Report &report);
std::optional<Advice> inspectUvmSequences(const slang::ast::CallExpression &call,
                                          const slang::ast::SubroutineSymbol &method,
                                          const slang::ast::ClassType &owner, const Report &report);
// Return the object that this branch of a condition proves to be an item, not a sequence.
const slang::ast::Expression *provenItem(const slang::ast::Expression &condition, bool branch);
std::optional<Advice> inspectUvmConstruction(const slang::ast::NewClassExpression &expr,
                                             const Report &report);
std::optional<Advice> inspectBooleanGuard(const slang::ast::Expression &condition,
                                          const Report &report);
} // namespace kl
