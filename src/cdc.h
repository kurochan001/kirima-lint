// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace kl {
// Whole registers with one clocked writer. Keep clock identity separate from
// edge polarity and use resolved symbols, including for references in macros.
struct ClockedWrite {
    const slang::ast::Symbol *clock;
    std::string_view edge;
    const slang::ast::AssignmentExpression *assignment;
};
using ClockedWrites = std::map<const slang::ast::Symbol *, ClockedWrite>;
const slang::ast::Expression *continuousDriver(const slang::ast::Symbol &signal,
                                               const slang::analysis::AnalysisManager &manager);
void inspectCdc(AdviceList &result, const slang::ast::InstanceBodySymbol &body, const Context &ctx,
                const ClockedWrites &writes, const slang::analysis::AnalysisManager &manager);
} // namespace kl
