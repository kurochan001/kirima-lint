// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ddr.h"
#include <cmath>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryOperator;

// Limit unit conversions to positive real literals and real parameters.
// A variable scale could change between observations.
std::optional<double> scale(const Expression &operand) {
    const auto &e = operand.unwrapImplicitConversions();
    double factor;
    if (auto literal = e.as_if<RealLiteral>())
        factor = literal->getValue();
    else {
        auto s = e.kind == ExpressionKind::NamedValue ? e.getSymbolReference() : nullptr;
        auto p = s ? s->as_if<ParameterSymbol>() : nullptr;
        if (!p || !p->getValue().isReal())
            return {};
        factor = p->getValue().real();
    }
    if (!std::isfinite(factor) || factor <= 0)
        return {};
    return factor;
}

struct Reading {
    SourceLocation site;
    double divisor;
};

std::optional<Reading> readTime(const Expression &operand, bool allowUnscaled = false) {
    auto value = &operand.unwrapImplicitConversions();
    double divisor = 1;
    if (auto ratio = value->as_if<BinaryExpression>(); ratio && ratio->op == Op::Divide) {
        auto factor = scale(ratio->right());
        if (!factor)
            return {};
        divisor = *factor;
        value = &ratio->left().unwrapImplicitConversions();
    }
    if (!allowUnscaled && divisor == 1)
        return {};
    auto call = value->as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->getSubroutineName() != "$realtime")
        return {};
    return Reading{call->sourceRange.start(), divisor};
}

// Require a runtime variable on the other side. In particular, do not flag
// time-zero sentinels or a comparison of two readings of the current time.
bool hasVariable(const Expression &expr) {
    const auto &e = expr.unwrapImplicitConversions();
    if (e.kind == ExpressionKind::NamedValue) {
        auto symbol = e.getSymbolReference();
        return symbol && (symbol->kind == SymbolKind::Variable || symbol->kind == SymbolKind::Net);
    }
    if (auto op = e.as_if<BinaryExpression>(); op && OpInfo::isArithmetic(op->op))
        return hasVariable(op->left()) || hasVariable(op->right());
    return false;
}
} // namespace

AdviceList inspectTimeCast(const ConversionExpression &expr, const Report &report) {
    if (expr.isImplicit() || !expr.type->isIntegral())
        return {};
    auto product = expr.operand().unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!product || product->op != Op::Multiply || !product->type->isFloating())
        return {};
    auto reading = readTime(product->left());
    auto factor = scale(product->right());
    if (!reading || factor != reading->divisor)
        return {};
    return {{"KL-TB-014",
             expr.sourceRange.start(),
             report.local(
                 "Dividing and multiplying $realtime by the same factor can lose ticks "
                 "before this integer cast. Check the local time unit and use $time "
                 "when it resolves the required ticks.",
                 "$realtime を同じ係数で割って掛け直すと、整数に戻す前に精度を失うことが"
                 "あります。時間単位を確認し、必要な刻みを表せる場合は $time を検討してください。"),
             {{"divisor", reading->divisor}, {"castWidth", expr.type->getBitWidth()}},
             {{reading->site, report.local("real-valued time", "実数の時刻")},
              {product->opRange.start(), report.local("scale back", "元の尺度へ戻す乗算")}},
             expr.sourceRange.end()}};
}

AdviceList inspectTimeEquality(const BinaryExpression &expr, const Report &report) {
    if ((expr.op != Op::Equality && expr.op != Op::Inequality) || !expr.left().type->isFloating() ||
        !expr.right().type->isFloating())
        return {};
    auto reading = readTime(expr.left());
    bool left = reading.has_value();
    if (!left)
        reading = readTime(expr.right());
    auto &other = left ? expr.right() : expr.left();
    if (!reading || !hasVariable(other))
        return {};
    return {{"KL-TB-015",
             expr.opRange.start(),
             report.local("An exact comparison of scaled $realtime can treat distinct ticks as "
                          "equal late in a run. Compare integer ticks in a common unit.",
                          "単位を換算した $realtime の等値比較では、長時間の実行で異なる時刻が"
                          "同じに見えることがあります。同じ刻みの整数で比較してください。"),
             {{"operator", OpInfo::getText(expr.op)},
              {"timeOperand", left ? "left" : "right"},
              {"divisor", reading->divisor}},
             {{reading->site, report.local("real-valued time", "実数の時刻")},
              {other.sourceRange.start(), report.local("compared value", "比較対象")}},
             expr.opRange.end()}};
}

AdviceList inspectTimeDelay(const DelayControl &delay, const Report &report) {
    auto diff = delay.expr.unwrapImplicitConversions().as_if<BinaryExpression>();
    double multiplier = 1;
    if (diff && diff->op == Op::Multiply) {
        auto factor = scale(diff->right());
        if (!factor)
            return {};
        multiplier = *factor;
        diff = diff->left().unwrapImplicitConversions().as_if<BinaryExpression>();
    }
    if (!diff || diff->op != Op::Subtract || !diff->type->isFloating())
        return {};
    auto reading = readTime(diff->right(), true);
    if (!reading || !hasVariable(diff->left()))
        return {};
    return {{"KL-TB-016",
             diff->opRange.start(),
             report.local("Subtracting $realtime from an absolute target can lose precision for "
                          "short delays late in a run. Check the rounded delay in integer ticks.",
                          "絶対時刻から $realtime を引くと、長時間の実行で短い遅延の精度を失う"
                          "ことがあります。丸め後の遅延を整数の刻みで確認してください。"),
             {{"divisor", reading->divisor}, {"multiplier", multiplier}},
             {{delay.sourceRange.start(), report.local("delay control", "遅延制御")},
              {reading->site, report.local("real-valued time", "実数の時刻")}},
             diff->opRange.end()}};
}
} // namespace kl
