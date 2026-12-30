// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
SourceLocation adjacentDirective(const DefinitionSymbol &def, const TimeScale &scale) {
    // Only attribute a directive when its token precedes this definition and
    // both components agree with the elaborated scale.
    auto syntax = def.getSyntax();
    if (!syntax)
        return {};
    const syntax::TimeScaleDirectiveSyntax *last = nullptr;
    for (auto trivia : syntax->getFirstToken().trivia()) {
        if (auto node = trivia.syntax();
            node && node->kind == syntax::SyntaxKind::TimeScaleDirective)
            last = &node->as<syntax::TimeScaleDirectiveSyntax>();
    }
    if (!last || last->timeUnit.rawText() != scale.base.toString() ||
        last->timePrecision.rawText() != scale.precision.toString())
        return {};
    return last->getFirstToken().location();
}
} // namespace

void observeDelay(Context &ctx, const DelayControl &delay, const ProceduralBlockSymbol &process,
                  const std::string &instance) {
    auto scope = process.getParentScope();
    const auto &expr = delay.expr.unwrapImplicitConversions();
    if (!scope || !expr.syntax ||
        (expr.kind != ExpressionKind::IntegerLiteral && expr.kind != ExpressionKind::RealLiteral))
        return;
    if (auto value = expr.as_if<IntegerLiteral>();
        value && (value->getValue().hasUnknown() || bool(value->getValue() == 0)))
        return;
    if (auto value = expr.as_if<RealLiteral>(); value && value->getValue() == 0)
        return;
    auto body = scope->getContainingInstance();
    auto scale = scope->getTimeScale();
    auto site = ctx.location(delay.sourceRange.start());
    if (!body || !scale || site.is_null())
        return;
    auto &def = body->getDefinition();
    auto key = Json::array({site, instance, expr.syntax->toString(), def.name});
    TimeObservation value{scale->toString(), ctx.location(def.location),
                          ctx.location(adjacentDirective(def, *scale))};
    auto [it, inserted] = ctx.report.delays.try_emplace(std::move(key), std::move(value));
    if (!inserted)
        it->second.ambiguous = true;
}

void compareDelays(Report &report, const Report &other) {
    size_t matched = 0;
    for (const auto &[key, current] : report.delays) {
        auto it = other.delays.find(key);
        if (it == other.delays.end() || current.ambiguous || it->second.ambiguous)
            continue;
        ++matched;
        auto &alt = it->second;
        if (current.scale == alt.scale)
            continue;
        auto &f = report.add(
            "KL-TB-008",
            report.local(
                "The same delay has a different time scale in the alternate source order. ",
                "同じ遅延の時間単位・精度がファイル順で変わります。") +
                current.scale + " / " + alt.scale +
                report.local(". Check local timeunit and timeprecision.",
                             "。timeunit と timeprecision を確認してください。"),
            key[0], "advice");
        f["instances"] = Json::array({key[1]});
        f["evidence"] = {{"delay", key[2]},
                         {"module", key[3]},
                         {"primary", current.scale},
                         {"alternate", alt.scale}};
        auto related = [&](Json loc, const std::string &message) {
            if (!loc.is_null()) {
                loc["message"] = message;
                f["relatedLocations"].push_back(std::move(loc));
            }
        };
        related(current.module, report.local("module scope", "モジュールの宣言"));
        related(current.directive, report.local("primary timescale", "元の設定"));
        related(alt.directive, report.local("alternate timescale", "比較先の設定"));
    }
    report.timing = {{"primarySites", report.delays.size()},
                     {"alternateSites", other.delays.size()},
                     {"matchedSites", matched}};
}
} // namespace kl
