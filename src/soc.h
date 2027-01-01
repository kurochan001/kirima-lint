// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"

namespace kl {
AdviceList inspectSocTimer(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSocVector(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSocMonitor(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSocCvxif(const slang::ast::InstanceSymbol &instance, const Report &report);
} // namespace kl
