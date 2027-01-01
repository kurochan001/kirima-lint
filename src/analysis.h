// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include "lint.h"
#include <map>
#include <set>
#include <slang/diagnostics/DiagnosticEngine.h>
#include <slang/text/SourceManager.h>

namespace slang::syntax {
class SyntaxTree;
}
namespace slang::analysis {
class AnalysisManager;
}
namespace slang::ast {
class RootSymbol;
class InstanceBodySymbol;
class CallExpression;
class DelayControl;
class ProceduralBlockSymbol;
class Symbol;
} // namespace slang::ast

namespace kl {
struct Context {
    Report &report;
    struct File {
        std::string path;
        std::string_view bytes;
        std::vector<size_t> lines;
        std::vector<std::pair<size_t, size_t>> tokens;
        std::map<size_t, std::string> owners;
        bool external = false;
        bool validUtf8 = true;
    };
    std::map<slang::BufferID, File> files;
    void indexSource(const slang::syntax::SyntaxTree &tree);
    slang::SourceLocation argumentSpelling(slang::SourceLocation loc, std::string_view raw) const;
    Json location(slang::SourceRange range) const;
    bool matchesRole(slang::SourceLocation loc, std::string_view role) const;
    bool applies(slang::SourceLocation loc, std::string_view rule) const;
    slang::SourceManager &sm;
    slang::DiagnosticEngine &engine;
    Context(Report &report, slang::SourceManager &sm, slang::DiagnosticEngine &engine,
            const slang::Diagnostics &diagnostics);
    std::multimap<slang::SourceLocation, const slang::Diagnostic *> byLocation;
    std::set<const slang::Diagnostic *> merged;
    using CastSite = std::pair<slang::SourceLocation, std::string>;
    using TypePairs = std::set<std::pair<std::string, std::string>>;
    std::map<CastSite, TypePairs> castTypes;
    void indexCasts(const slang::ast::RootSymbol &root);
    struct PartialAssignment {
        const slang::ast::Symbol *variable;
        slang::SourceLocation assignment;
    };
    std::map<const slang::ast::ProceduralBlockSymbol *, std::vector<PartialAssignment>> partial;
    slang::Diagnostics *raw = nullptr; // analysis diagnostics before slang merges instances

    std::map<const slang::ast::InstanceBodySymbol *, Strings> paths;
    using PortWidths = std::pair<uint64_t, uint64_t>;
    std::map<slang::SourceLocation, std::map<PortWidths, std::set<std::string>>> portTargets;
    static const slang::ast::InstanceBodySymbol *diagnosticBody(const slang::Diagnostic &diag);
    void addInstances(Json &finding, const slang::Diagnostic &diag) const;
    Json location(slang::SourceLocation loc) const;
    void relate(Json &f, slang::SourceLocation loc, const std::string &message) const;
    void relate(Json &f, slang::SourceRange range, const std::string &message) const;
    void macroOrigin(Json &f, slang::SourceLocation loc) const;
    const slang::Diagnostic *find(std::string_view name, slang::SourceLocation at) const;
    void merge(Json &f, const slang::Diagnostic &diag);
    bool collect(const slang::Diagnostics &diagnostics, std::string_view stage);
};
struct FormatIssue {
    std::string id;
    slang::SourceRange site, format;
    std::string message;
    Json evidence;
};
std::vector<FormatIssue> inspectFormats(const slang::ast::CallExpression &call, const Context &ctx);
void observeDelay(Context &ctx, const slang::ast::DelayControl &delay,
                  const slang::ast::ProceduralBlockSymbol &process, const std::string &instance);
void compareDelays(Report &report, const Report &other);
void trackFlow(Context &context, slang::analysis::AnalysisManager &manager);
void ignoreLoopIndices(Context &context, const slang::ast::RootSymbol &root);
void orderDiagnostics(Context &context, const slang::ast::RootSymbol &root);
void runRules(Context &context, const slang::ast::RootSymbol &root,
              const slang::analysis::AnalysisManager &manager);
} // namespace kl
