// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once
#include "optional.h"
#include <slang/ast/ASTVisitor.h>

namespace kl {
// Visit one module, including its subroutines and active generate blocks.
// Each child instance is inspected on its own.
template <typename T>
struct ModuleVisitor : slang::ast::ASTVisitor<T, slang::ast::VisitFlags::AllGood> {
    void handle(const slang::ast::InstanceSymbol &) {}
    void handle(const slang::ast::GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            this->visitDefault(block);
    }
};

// A whole variable or net, seen through implicit and explicit conversions.
const slang::ast::ValueSymbol *wholeSignal(const slang::ast::Expression &expr);
const slang::ast::Expression &withoutCasts(const slang::ast::Expression &expr);
// A module-level declaration, in contrast to a local variable or an argument.
bool inModule(const slang::ast::Symbol &symbol);

AdviceList inspectTicketOrder(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectPartialLoop(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectHiddenInputs(const slang::ast::InstanceBodySymbol &body, const Report &report,
                               const slang::analysis::AnalysisManager &manager);
AdviceList inspectTimeZero(const slang::ast::InstanceBodySymbol &body, const Report &report,
                           const slang::analysis::AnalysisManager &manager);
AdviceList inspectResetReady(const slang::ast::InstanceBodySymbol &body, const Report &report,
                             const slang::analysis::AnalysisManager &manager);
AdviceList inspectUnknownLimit(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectFixedVector(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectStartupCover(const slang::ast::InstanceBodySymbol &body, const Report &report);
AdviceList inspectVerilatorSequence(const slang::ast::ConcurrentAssertionStatement &stmt,
                                    const Report &report);
AdviceList inspectYosysPath(const slang::ast::InstanceBodySymbol &body, const Report &report);
} // namespace kl
