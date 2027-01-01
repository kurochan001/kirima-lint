// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Specializations of one class repeat the declaration. Compare locations, so
// that sampling in any of them counts for the covergroup in the source.
struct Groups : ASTVisitor<Groups, VisitFlags::AllGood> {
    std::map<SourceLocation, SourceLocation> constructed;
    std::map<SourceLocation, const CovergroupType *> types;
    std::set<SourceLocation> sampled;

    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated())
            visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void handle(const NewCovergroupExpression &expr) {
        if (auto group = expr.type->getCanonicalType().as_if<CovergroupType>()) {
            constructed.try_emplace(group->location, expr.sourceRange.start());
            types.try_emplace(group->location, group);
        }
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        if (!call.isSystemCall() && call.getSubroutineName() == "sample" && call.thisClass()) {
            auto &type = call.thisClass()->type->getCanonicalType();
            if (auto group = type.as_if<CovergroupType>())
                mark(*group);
        }
        visitDefault(call);
    }
    // A derived covergroup samples the points that it inherits.
    void mark(const CovergroupType &group) {
        sampled.insert(group.location);
        if (auto base = group.getBaseGroup())
            if (auto parent = base->getCanonicalType().as_if<CovergroupType>())
                mark(*parent);
    }
};

bool hasEvent(const CovergroupType &group) {
    if (group.getCoverageEvent())
        return true;
    auto base = group.getBaseGroup();
    auto parent = base ? base->getCanonicalType().as_if<CovergroupType>() : nullptr;
    return parent && hasEvent(*parent);
}

bool inUvm(const Symbol &symbol) {
    for (auto scope = symbol.getParentScope(); scope; scope = scope->asSymbol().getParentScope())
        if (scope->asSymbol().kind == SymbolKind::Package && scope->asSymbol().name == "uvm_pkg")
            return true;
    return false;
}
} // namespace

AdviceList inspectSampling(const RootSymbol &root, const Report &report) {
    Groups groups;
    root.visit(groups);
    AdviceList result;
    for (auto &[site, created] : groups.constructed) {
        auto &group = *groups.types.at(site);
        if (groups.sampled.contains(site) || hasEvent(group) || inUvm(group))
            continue;
        // An embedded covergroup type is anonymous. Its property has the name.
        auto name = group.name;
        if (name.empty() && group.getParentScope())
            for (auto &field : group.getParentScope()->membersOfType<ClassPropertySymbol>())
                if (field.location == site)
                    name = field.name;
        result.push_back(
            {"KL-COV-011",
             site,
             report.local("This covergroup has no sampling event and the analyzed sources never "
                          "call sample(). Its coverage stays at zero.",
                          "サンプリングイベントがなく、解析したソースに sample() の呼び出しも"
                          "ありません。カバレッジは 0 のままです。"),
             {{"covergroup", name}},
             {{created, report.local("construction", "生成箇所")}},
             site + name.size()});
    }
    return result;
}
} // namespace kl
