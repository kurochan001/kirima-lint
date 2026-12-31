// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class ConcatenationExpression;
class ConversionExpression;
} // namespace slang::ast

namespace kl {
AdviceList inspectDdrComparison(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectDdrConcat(const slang::ast::ConcatenationExpression &expr, const Report &report);
AdviceList inspectDdrReset(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
AdviceList inspectHandshake(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectStrobe(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectTimeCast(const slang::ast::ConversionExpression &expr, const Report &report);
AdviceList inspectTimeEquality(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectTimeDelay(const slang::ast::DelayControl &delay, const Report &report);
AdviceList inspectConstantDecision(const slang::ast::Expression &expr, bool isReturn,
                                   const Report &report);
} // namespace kl
