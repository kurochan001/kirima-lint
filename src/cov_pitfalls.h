// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace slang::ast {
class CoverageBinSymbol;
}

namespace kl {
AdviceList inspectTransitions(const slang::ast::CoverageBinSymbol &bin, const Report &report);
AdviceList inspectMeasurement(const slang::ast::ProceduralBlockSymbol &block, const Report &report,
                              const std::string &instance);
} // namespace kl
