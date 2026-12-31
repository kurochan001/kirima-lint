// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class CaseStatement;
}

namespace kl {
AdviceList inspectUnrCase(const slang::ast::CaseStatement &stmt, const Report &report);

struct UnrWrites {
    std::map<const slang::ast::VariableSymbol *,
             std::vector<const slang::ast::AssignmentExpression *>>
        assignments;
    std::set<const slang::ast::InstanceBodySymbol *> bodies;
    std::set<slang::SourceLocation> excluded;
    bool exclusive(const slang::ast::VariableSymbol &var,
                   const slang::ast::ProceduralBlockSymbol &block,
                   const slang::analysis::AnalysisManager &manager) const;
};
UnrWrites collectUnrWrites(const slang::ast::RootSymbol &root);
CoverageFindings inspectUnrToggle(const UnrWrites &writes, const Report &report,
                                  const slang::analysis::AnalysisManager &manager);
AdviceList inspectUnrCover(const slang::ast::ConcurrentAssertionStatement &stmt,
                           const Report &report);
CoverageFindings inspectUnrStates(const UnrWrites &writes, const Report &report,
                                  const slang::analysis::AnalysisManager &manager);
AdviceList inspectRepeatedCovers(const slang::ast::InstanceBodySymbol &body, const Report &report);
} // namespace kl
