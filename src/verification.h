// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class StatementList;
}

namespace kl {
AdviceList inspectVerificationArith(const slang::ast::InstanceBodySymbol &body,
                                    const Report &report,
                                    const slang::analysis::AnalysisManager &manager);
AdviceList inspectVerificationEdges(const slang::ast::InstanceBodySymbol &body,
                                    const Report &report,
                                    const slang::analysis::AnalysisManager &manager);
AdviceList inspectVerificationSetup(const slang::ast::InstanceBodySymbol &body,
                                    const Report &report,
                                    const slang::analysis::AnalysisManager &manager);
AdviceList inspectVerificationUvm(const slang::ast::SubroutineSymbol &method, const Report &report);
AdviceList inspectVerificationUvm(const slang::ast::ProceduralBlockSymbol &block,
                                  const Report &report);
AdviceList inspectVerificationTb(const slang::ast::SubroutineSymbol &method, const Report &report);
AdviceList inspectVerificationTb(const slang::ast::ProceduralBlockSymbol &block,
                                 const Report &report);
AdviceList inspectStreamSlots(const slang::ast::StatementList &list,
                              const slang::ast::ProceduralBlockSymbol *process,
                              const Report &report);
} // namespace kl
