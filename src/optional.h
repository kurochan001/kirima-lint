// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "analysis.h"

namespace slang::ast {
class VariableSymbol;
class Expression;
class AssignmentExpression;
class PortSymbol;
class StreamingConcatenationExpression;
} // namespace slang::ast

namespace kl {
struct Advice {
    std::string id;
    slang::SourceLocation site;
    std::string message;
    Json evidence;
    std::vector<std::pair<slang::SourceLocation, std::string>> related;
};
using AdviceList = std::vector<Advice>;
AdviceList inspectDrivers(const slang::ast::VariableSymbol &var, const slang::ast::Expression *init,
                          const Context &ctx, const slang::analysis::AnalysisManager &manager);
AdviceList inspectCombinational(const slang::ast::ProceduralBlockSymbol &block,
                                const Report &report);
AdviceList inspectPortKind(const slang::ast::PortSymbol &port, const Report &report);
AdviceList inspectAssignment(const slang::ast::AssignmentExpression &expr, const Report &report);
AdviceList inspectStream(const slang::ast::StreamingConcatenationExpression &expr,
                         const Context &ctx);
} // namespace kl
