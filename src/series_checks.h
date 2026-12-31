// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"
#include <map>

namespace slang::ast {
class StatementList;
} // namespace slang::ast

namespace kl {
AdviceList inspectSeriesRtl(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSeriesSva(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSeriesEdge(const slang::ast::CallExpression &call, const Report &report);
AdviceList inspectChildAssumptions(const slang::ast::InstanceSymbol &instance,
                                   const Report &report);
AdviceList inspectSeriesCoverage(const slang::ast::StatementList &list, const Report &report);
using FirstUses = std::map<const slang::ast::Symbol *, const slang::ast::Expression *>;
AdviceList inspectRunControl(const slang::ast::StatementList &list, const Report &report,
                             const FirstUses &firstUses);
AdviceList inspectBridgeNames(const slang::ast::InstanceBodySymbol &body, const Report &report);
} // namespace kl
