// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/CoverSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
bool randomCall(const CallExpression &call) {
    if (!call.isSystemCall())
        return false;
    auto name = call.getSubroutineName();
    auto args = call.arguments();
    if (name == "$urandom")
        return args.empty();
    if (name != "$urandom_range" || args.empty() || args.size() > 2)
        return false;
    uint32_t limits[] = {0, 0};
    for (size_t i = 0; i < args.size(); ++i) {
        auto lit = args[i]->unwrapImplicitConversions().as_if<IntegerLiteral>();
        if (!lit || lit->getValue().hasUnknown())
            return false;
        auto value = lit->getValue().as<uint32_t>();
        if (!value)
            return false;
        limits[i] = *value;
    }
    return limits[0] != limits[1];
}

// A driver's static prefix can represent several writes within a process.
// Check all elaborated processes too. A force, a hierarchical write or a second
// assignment in one process may not have a separate entry in getDrivers().
struct Writes : ASTVisitor<Writes, VisitFlags::AllCanonical> {
    std::map<SourceLocation, SourceLocation> references;
    std::map<const Expression *, const CallExpression *> random;
    std::set<const InstanceBodySymbol *> bodies;
    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated() && bodies.insert(&body).second)
            visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void handle(const CoverpointSymbol &) {}
    void handle(const ValueExpressionBase &expr) {
        const auto &symbol = expr.symbol;
        if (symbol.kind != SymbolKind::Variable || !symbol.getParentScope() ||
            symbol.getParentScope()->asSymbol().kind != SymbolKind::InstanceBody)
            return;
        auto site = expr.sourceRange.start();
        auto [it, inserted] = references.emplace(symbol.location, site);
        if ((!inserted && it->second != site) || expr.kind != ExpressionKind::NamedValue)
            it->second = {};
    }
    void handle(const ExpressionStatement &stmt) {
        auto assign = stmt.expr.as_if<AssignmentExpression>();
        if (assign && assign->isBlocking() && !assign->isCompound() && !assign->timingControl &&
            !assign->isLValueArg() && assign->left().kind == ExpressionKind::NamedValue) {
            auto call = assign->right().unwrapImplicitConversions().as_if<CallExpression>();
            if (call && randomCall(*call))
                random.emplace(&assign->left(), call);
        }
        visitDefault(stmt);
    }
};

struct CrossCheck {
    const InstanceBodySymbol &body;
    const Report &report;
    const analysis::AnalysisManager &manager;
    const Writes &writes;

    const CallExpression *source(const VariableSymbol &var) {
        if (var.getParentScope() != &body || var.getInitializer() ||
            !var.getType().isSimpleBitVector())
            return nullptr;
        auto drivers = manager.getDrivers(var);
        if (drivers.size() != 1)
            return nullptr;
        const auto *driver = drivers.front();
        auto proc = driver->containingSymbol->as_if<ProceduralBlockSymbol>();
        if (!proc || proc->procedureKind != ProceduralBlockKind::Initial ||
            driver->flags != analysis::DriverFlags::None ||
            driver->kind != analysis::DriverKind::Procedural)
            return nullptr;
        auto ref = writes.random.find(driver->path.lsp);
        auto use = writes.references.find(var.location);
        if (ref == writes.random.end() || use == writes.references.end() ||
            use->second != driver->path.lsp->sourceRange.start())
            return nullptr;
        return ref->second;
    }

    std::optional<Advice> inspect(const CovergroupType &group, const CoverCrossSymbol &cross) {
        auto syntax =
            cross.getSyntax() ? cross.getSyntax()->as_if<syntax::CoverCrossSyntax>() : nullptr;
        if (!syntax || syntax->openBrace || cross.getIffExpr() || cross.targets.size() < 2)
            return {};
        Advice item{
            "KL-COV-001",
            cross.location,
            report.local("All cross axes have direct random drivers. Check seed sensitivity and "
                         "consider directed samples for important combinations.",
                         "cross の全軸が乱数で駆動されています。シードによる偏りを確認し、"
                         "重要な組み合わせには指定値での試験も検討してください。"),
            {{"covergroup", group.name}, {"cross", cross.name}, {"axes", Json::array()}},
            {}};
        std::set<const VariableSymbol *> seen;
        for (const auto *point : cross.targets) {
            auto decl = point && point->getSyntax()
                            ? point->getSyntax()->as_if<syntax::CoverpointSyntax>()
                            : nullptr;
            if (!decl || decl->openBrace || point->getIffExpr())
                return {};
            const auto &expr = point->getCoverageExpr().unwrapImplicitConversions();
            auto ref =
                expr.kind == ExpressionKind::NamedValue ? expr.getSymbolReference() : nullptr;
            auto var =
                ref && ref->kind == SymbolKind::Variable ? ref->as_if<VariableSymbol>() : nullptr;
            if (!var || !seen.insert(var).second)
                return {};
            auto call = source(*var);
            if (!call)
                return {};
            item.evidence["axes"].push_back({{"coverpoint", point->name},
                                             {"variable", var->name},
                                             {"generator", call->getSubroutineName()}});
            item.related.emplace_back(point->location, report.local("cross axis", "cross の軸"));
            item.related.emplace_back(call->sourceRange.start(),
                                      report.local("random driver", "乱数による駆動"));
        }
        return item;
    }
};
} // namespace

CoverageFindings inspectCoverage(const RootSymbol &root, const Report &report,
                                 const analysis::AnalysisManager &manager) {
    Writes writes;
    root.visit(writes);
    CoverageFindings result;
    for (const auto *body : writes.bodies) {
        if (body->getDefinition().definitionKind != DefinitionKind::Module)
            continue;
        CrossCheck check{*body, report, manager, writes};
        for (const auto &group : body->membersOfType<CovergroupType>()) {
            if (group.getCoverageEvent() || !group.getArguments().empty() ||
                !group.getBody().options.empty())
                continue;
            for (const auto &cross : group.getBody().membersOfType<CoverCrossSymbol>()) {
                if (auto item = check.inspect(group, cross))
                    result[body].push_back(std::move(*item));
            }
        }
    }
    return result;
}
} // namespace kl
