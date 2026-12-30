// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include "lint.h"
#include <set>
#include <slang/diagnostics/DiagnosticEngine.h>
#include <slang/text/SourceManager.h>

namespace slang::ast {
class RootSymbol;
}

namespace kl {
struct Context {
    Report &report;
    slang::SourceManager &sm;
    slang::DiagnosticEngine &engine;
    const slang::Diagnostics &compilationDiagnostics;
    std::set<const slang::Diagnostic *> merged;

    Json location(slang::SourceLocation loc) const;
    void relate(Json &f, slang::SourceLocation loc, const std::string &message) const;
    void macroOrigin(Json &f, slang::SourceLocation loc) const;
    const slang::Diagnostic *find(std::string_view name, slang::SourceLocation at) const;
    void merge(Json &f, const slang::Diagnostic &diag);
    bool collect(const slang::Diagnostics &diagnostics, std::string_view stage);
};
void runRules(Context &context, const slang::ast::RootSymbol &root);
} // namespace kl
