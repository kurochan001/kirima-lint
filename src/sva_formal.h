// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"
#include <slang/ast/expressions/AssertionExpr.h>

namespace kl {
AdviceList inspectSvaConstraints(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectSvaTiming(const slang::ast::BinaryAssertionExpr &imp, const std::string &clock,
                            bool disabled, const Report &report);
AdviceList inspectSvaEndpoints(const slang::ast::BinaryAssertionExpr &imp, const std::string &clock,
                               bool disabled, const Report &report);
AdviceList inspectSvaFormal(const slang::ast::ConcurrentAssertionStatement &stmt,
                            const Report &report);
} // namespace kl
