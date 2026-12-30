// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/DataFlowAnalysis.h>
#include <slang/ast/statements/MiscStatements.h>

namespace kl {
using namespace slang::analysis;
using namespace slang::ast;

void trackImplicitLatches(Context &ctx, AnalysisManager &manager) {
    // Keep slang's normal flow analysis and diagnostics. Inspect its final
    // assignment intervals before they go out of scope. Our manager is single-threaded.
    manager.setCustomDFAProvider([&ctx](AnalysisContext &context, const Symbol &symbol,
                                        const AnalyzedProcedure *parent) {
        DefaultDFA flow(context, symbol, true);
        flow.run();
        if (flow.bad)
            return AnalyzedProcedure(symbol, parent);
        AnalyzedProcedure result(context, symbol, parent, flow);
        auto block = symbol.as_if<ProceduralBlockSymbol>();
        if (block && block->procedureKind == ProceduralBlockKind::Always &&
            result.getSensitivityList().kind == SensitivityList::Kind::Implicit) {
            flow.visitPartiallyAssigned(true, [&](const Symbol &variable, const Expression &expr) {
                ctx.partial[block].push_back({&variable, expr.sourceRange.start()});
            });
        }
        return result;
    });
}
} // namespace kl
