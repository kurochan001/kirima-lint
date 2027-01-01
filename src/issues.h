// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ClassType;
class Constraint;
class CoverpointSymbol;
class DistExpression;
class WhileLoopStatement;
} // namespace slang::ast

// Checks from defects and ambiguities found while verifying kirimasim.
namespace kl {
AdviceList inspectHeldDelay(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
AdviceList inspectSharedIndex(const slang::ast::InstanceBodySymbol &body, const Report &report);

AdviceList inspectTaskArguments(const slang::ast::SubroutineSymbol &task, const Report &report);
AdviceList inspectSharedDisable(const slang::ast::SubroutineSymbol &task, const Report &report);

AdviceList inspectObjectReads(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
AdviceList inspectEndOfFile(const slang::ast::WhileLoopStatement &loop, const Report &report);
AdviceList inspectStartupEdge(const slang::ast::InstanceBodySymbol &body, const Report &report);

AdviceList inspectConstraintItem(const slang::ast::Constraint &item, const Report &report);
AdviceList inspectRangeWeight(const slang::ast::DistExpression &expr, const Report &report);
AdviceList inspectArraySize(const slang::ast::ClassType &type, const Report &report);

AdviceList inspectEmptyBins(const slang::ast::CoverpointSymbol &point, const Report &report);

// A design that turns vacuous pass actions off needs no advice about them.
bool disablesVacuousPass(const slang::ast::RootSymbol &root);
AdviceList inspectPassAction(const slang::ast::ConcurrentAssertionStatement &stmt,
                             const Report &report);
AdviceList inspectAssertionControl(const slang::ast::RootSymbol &root, const Report &report);

// The source text of an expression without comments and line breaks.
std::string sourceText(const slang::ast::Expression &expr);
// A control that lets time or other processes advance. A constant #0 does not count.
bool suspends(const slang::ast::Statement &stmt);
} // namespace kl
