// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ClassType;
class MemberAccessExpression;
class NamedValueExpression;
class StatementList;
} // namespace slang::ast

namespace kl {
// Checks from the kirimasim-uvm-tests results. KL-TB-054 also inspects library code,
// so that a macro expanded inside uvm_pkg is reported at its expansion.
AdviceList inspectParenMember(const slang::ast::MemberAccessExpression &expr, const Context &ctx);
// KL-UVM-025, 027, 028 and 030 inspect the methods that a class outside uvm_pkg declares.
AdviceList inspectSuiteClass(const slang::ast::ClassType &type, const Context &ctx);
AdviceList inspectSuiteReset(const slang::ast::StatementList &list, const Report &report);
AdviceList inspectSuiteEnum(const slang::ast::NamedValueExpression &expr, const Report &report);
} // namespace kl
