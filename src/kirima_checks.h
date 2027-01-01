// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "uvm_contracts.h"

namespace slang::ast {
class StatementList;
class CaseStatement;
} // namespace slang::ast

namespace kl {
AdviceList inspectKirimaPatterns(const slang::ast::CallExpression &call, const Report &report);
AdviceList inspectKirimaReporting(const slang::ast::CallExpression &call, const Report &report);
AdviceList inspectKirimaFrontdoor(const slang::ast::CallExpression &call, const Report &report);
AdviceList inspectKirimaBus(const slang::ast::BinaryExpression &expr, const Report &report);
// Add the comparisons under this || or && that also handle the plain kind.
void groupKirimaKinds(const slang::ast::BinaryExpression &expr,
                      std::set<const slang::ast::Expression *> &grouped);
AdviceList inspectKirimaBusCase(const slang::ast::CaseStatement &stmt, const Report &report);
AdviceList inspectKirimaState(const slang::ast::StatementList &list, const Report &report);
} // namespace kl
