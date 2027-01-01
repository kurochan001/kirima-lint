// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ConversionExpression;
class Scope;
} // namespace slang::ast

namespace kl {
AdviceList inspectStaleReads(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
AdviceList inspectFillParameter(const slang::ast::ConversionExpression &expr, const Report &report);
AdviceList inspectEndlessRun(const slang::ast::RootSymbol &root, const Context &ctx);
AdviceList inspectHiddenChanges(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectDriveReads(const slang::ast::Statement &process, const slang::ast::Scope &scope,
                             const Report &report);
AdviceList inspectProgramForks(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectIgnoredCasts(const slang::ast::Statement &process, const Report &report);
// Forms that a fixed release accepts but evaluates differently from the standard.
AdviceList inspectIcarusRtl(const slang::ast::RootSymbol &root, const Report &report);
AdviceList inspectIcarusTb(const slang::ast::RootSymbol &root, const Report &report);
AdviceList inspectVerilatorForms(const slang::ast::RootSymbol &root, const Report &report);
} // namespace kl
