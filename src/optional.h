// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "analysis.h"
#include <optional>

namespace slang::ast {
class VariableSymbol;
class Statement;
class SubroutineSymbol;
class Expression;
class ExpressionStatement;
class ConcurrentAssertionStatement;
class BlockStatement;
class BinaryExpression;
class ElementSelectExpression;
class ProceduralAssignStatement;
class AssignmentExpression;
class PortSymbol;
class InstanceSymbol;
class StreamingConcatenationExpression;
} // namespace slang::ast

namespace kl {
struct Advice {
    std::string id;
    slang::SourceLocation site;
    std::string message;
    Json evidence;
    std::vector<std::pair<slang::SourceLocation, std::string>> related;
    slang::SourceLocation end = {};
};
slang::SourceRange invocationRange(const slang::ast::CallExpression &call);
const slang::ast::Statement &sequenceBody(const slang::ast::Statement &statement);
using AdviceList = std::vector<Advice>;
AdviceList inspectSensitivity(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
std::optional<Advice> inspectGuard(const slang::ast::Expression &expr, const Report &report);
AdviceList inspectIndex(const slang::ast::ElementSelectExpression &expr, const Report &report);
AdviceList inspectDrivers(const slang::ast::VariableSymbol &var, const slang::ast::Expression *init,
                          const Context &ctx, const slang::analysis::AnalysisManager &manager);
AdviceList inspectSequential(const slang::ast::InstanceBodySymbol &body, const Context &ctx,
                             const slang::analysis::AnalysisManager &manager);
AdviceList inspectCombinational(const slang::ast::ProceduralBlockSymbol &block, const Context &ctx,
                                const slang::analysis::AnalysisManager &manager);
AdviceList inspectPortKind(const slang::ast::PortSymbol &port, const Report &report);
AdviceList inspectPortSwaps(const slang::ast::InstanceSymbol &instance, const Report &report);
AdviceList inspectAssignment(const slang::ast::AssignmentExpression &expr, const Report &report);
AdviceList inspectStream(const slang::ast::StreamingConcatenationExpression &expr,
                         const Context &ctx);
AdviceList inspectFork(const slang::ast::BlockStatement &block, const Report &report);
AdviceList inspectDispatch(const slang::ast::CallExpression &call, const Report &report);
AdviceList inspectHandle(const slang::ast::Expression &object, const slang::ast::Symbol &member,
                         slang::SourceLocation use, const Context &ctx);
AdviceList inspectLiteralWidth(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectWildcard(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectForce(const slang::ast::ProceduralAssignStatement &stmt,
                        const slang::ast::ProceduralBlockSymbol &proc, const Report &report);
std::optional<Advice> inspectObjection(const slang::ast::SubroutineSymbol &task,
                                       const Context &ctx);
std::optional<Advice> inspectUvm(const slang::ast::ExpressionStatement &stmt, const Context &ctx);
using CoverageFindings = std::map<const slang::ast::InstanceBodySymbol *, AdviceList>;
CoverageFindings inspectCoverage(const slang::ast::RootSymbol &root, const Report &report,
                                 const slang::analysis::AnalysisManager &manager);
AdviceList inspectProperty(const slang::ast::ConcurrentAssertionStatement &stmt,
                           const slang::ast::ProceduralBlockSymbol &block, const Report &report);
} // namespace kl
