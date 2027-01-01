// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ClassType;
class ConversionExpression;
class Scope;
} // namespace slang::ast

namespace kl {
AdviceList inspectStreamPadding(const slang::ast::ConversionExpression &expr, const Report &report);
AdviceList inspectStaticInit(const slang::ast::VariableSymbol &var, const Report &report);
AdviceList inspectStaticRecursion(const slang::ast::SubroutineSymbol &method, const Report &report);
AdviceList inspectNetReads(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectDelayValues(const slang::ast::Statement &process, const slang::ast::Scope &scope,
                              const Report &report);
AdviceList inspectWaitFork(const slang::ast::Statement &process, const Report &report);
AdviceList inspectClockvarReads(const slang::ast::Statement &process, const Report &report);
AdviceList inspectClassMembers(const slang::ast::ClassType &type, const Report &report);
AdviceList inspectPendingSequence(const slang::ast::ConcurrentAssertionStatement &stmt,
                                  const Report &report);
} // namespace kl
