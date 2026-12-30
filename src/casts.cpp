// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/types/Type.h>
#include <slang/ast/types/TypePrinter.h>
#include <slang/diagnostics/SysFuncsDiags.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::string describe(const Type &type) {
    // Bare typedef names (including generic T) can hide the actual class.
    TypePrinter printer;
    printer.options.printAKA = true;
    printer.append(type);
    return printer.toString();
}

// Specializations at one call site can have different outcomes. Bind only
// existing diagnostics to resolved class pairs and leave runtime casts alone.
struct Casts : ASTVisitor<Casts, VisitFlags::AllCanonical> {
    Context &ctx;
    std::map<Context::CastSite, std::set<std::string>> messages;
    explicit Casts(Context &c) : ctx(c) {}
    void handle(const CallExpression &call) {
        if (call.isSystemCall() && call.getSubroutineName() == "$cast" &&
            call.arguments().size() == 2) {
            const auto &dest = *call.arguments()[0]->type;
            const auto &src = *call.arguments()[1]->type;
            if (src.isClass() && dest.isClass()) {
                bool success = dest.isAssignmentCompatible(src);
                if (success || !src.isAssignmentCompatible(dest)) {
                    Context::CastSite key{call.sourceRange.start(), success ? "succeed" : "fail"};
                    auto it = ctx.castTypes.find(key);
                    if (it != ctx.castTypes.end()) {
                        it->second.emplace(describe(src), describe(dest));
                        // Compare using the public formatter so alias rendering
                        // is identical to the compiler's original diagnostic.
                        Diagnostic variant(diag::DynamicCastConst, key.first);
                        variant << src << dest << key.second;
                        messages[key].insert(ctx.engine.formatMessage(variant));
                    }
                }
            }
        }
        visitDefault(call);
    }
};
} // namespace

void Context::indexCasts(const RootSymbol &root) {
    Casts visitor(*this);
    root.visit(visitor);
    // Do not substitute the AST set if it misses even one observed pair.
    for (const auto &[site, diag] : byLocation) {
        if (diag->args.size() != 3 || engine.getOptionName(diag->code) != "dynamic-cast-const")
            continue;
        auto outcome = std::get_if<std::string>(&diag->args.back());
        if (!outcome)
            continue;
        auto it = castTypes.find({site, *outcome});
        if (it == castTypes.end())
            continue;
        if (!visitor.messages[it->first].contains(engine.formatMessage(*diag)))
            castTypes.erase(it);
    }
}
} // namespace kl
