// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class CaseStatement;
class CoverageBinSymbol;
class CoverpointSymbol;
class CoverCrossSymbol;
} // namespace slang::ast

namespace kl {
AdviceList inspectLaneTable(const slang::ast::CaseStatement &stmt, const Report &report);
AdviceList inspectAddressOr(const slang::ast::BinaryExpression &expr, const Report &report);
AdviceList inspectEndBoundary(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectReadback(const slang::ast::ProceduralBlockSymbol &block, const Report &report);
AdviceList inspectPaddedPort(const slang::ast::InstanceSymbol &symbol, const Report &report);
AdviceList inspectDefaultBin(const slang::ast::CoverageBinSymbol &bin, const Report &report);
AdviceList inspectWeight(const slang::ast::CoverpointSymbol &point, const Report &report);
AdviceList inspectWeight(const slang::ast::CoverCrossSymbol &cross, const Report &report);
AdviceList inspectDpiSlice(const slang::ast::CallExpression &call, const Report &report);
} // namespace kl
