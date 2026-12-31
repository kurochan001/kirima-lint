// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "template_checks.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/symbols/CoverSymbols.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

AdviceList inspectDefaultBin(const CoverageBinSymbol &bin, const Report &report) {
    if (bin.binsKind != CoverageBinSymbol::Bins || !bin.isDefault || bin.isDefaultSequence ||
        !bin.getParentScope())
        return {};
    auto point = bin.getParentScope()->asSymbol().as_if<CoverpointSymbol>();
    auto syntaxNode = bin.getSyntax();
    auto decl = syntaxNode ? syntaxNode->as_if<syntax::CoverageBinsSyntax>() : nullptr;
    if (!point || !decl)
        return {};
    auto init = decl->initializer->as_if<syntax::DefaultCoverageBinInitializerSyntax>();
    if (!init)
        return {};
    auto site = init->defaultKeyword.range();
    return {{"KL-COV-007",
             site.start(),
             report.local("A default bin records unmatched samples outside the coverpoint score. "
                          "Exclude it from coverage goals and unreachable-bin counts.",
                          "default ビンは他のビンに一致しない値を記録します。カバレッジの達成率と"
                          "未達目標の集計から除外してください。"),
             {{"coverpoint", point->name}, {"bin", bin.name}, {"array", bin.isArray}},
             {{point->location, report.local("coverpoint", "カバーポイント")}},
             site.end()}};
}

namespace {
template <typename T>
AdviceList inspectOptions(const T &symbol, const Report &report, std::string_view kind) {
    for (auto &option : symbol.options) {
        if (option.isTypeOption() || option.getName() != "weight")
            continue;
        auto assignment = option.getExpression().template as_if<AssignmentExpression>();
        if (!assignment)
            continue;
        auto &rhs = assignment->right();
        EvalContext ctx(symbol);
        auto value = rhs.eval(ctx);
        if (!value.isInteger() || value.hasUnknown() || value.isTrue())
            continue;
        auto site = rhs.sourceRange;
        return {{"KL-COV-008",
                 site.start(),
                 report.local(
                     "This item has zero weight in the covergroup instance score. "
                     "Check whether it should be a separate coverage goal.",
                     "この項目の重みは 0 で、カバーグループのインスタンス達成率に寄与しません。"
                     "個別の目標に含めるか確認してください。"),
                 {{"kind", kind}, {"name", symbol.name}, {"weight", 0}},
                 {{symbol.location, report.local("coverage item", "測定項目")}},
                 site.end()}};
    }
    return {};
}
} // namespace

AdviceList inspectWeight(const CoverpointSymbol &point, const Report &report) {
    return inspectOptions(point, report, "coverpoint");
}
AdviceList inspectWeight(const CoverCrossSymbol &cross, const Report &report) {
    return inspectOptions(cross, report, "cross");
}
} // namespace kl
