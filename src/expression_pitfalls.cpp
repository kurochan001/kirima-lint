// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "expression_pitfalls.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
AdviceList inspectArrayOrder(const Expression &left, const Expression &right,
                             const Report &report) {
    if (left.kind != ExpressionKind::NamedValue || right.kind != ExpressionKind::NamedValue)
        return {};
    auto dst = left.type->getCanonicalType().as_if<FixedSizeUnpackedArrayType>();
    auto src = right.type->getCanonicalType().as_if<FixedSizeUnpackedArrayType>();
    if (!dst || !src || !dst->isFixedSize() || !src->isFixedSize())
        return {};
    auto to = dst->range, from = src->range;
    if (from.width() != to.width() || (from.left < from.right) == (to.left < to.right))
        return {};
    auto target = left.getSymbolReference(), source = right.getSymbolReference();
    if (!target || !source)
        return {};
    auto pair = [&](int32_t i, int32_t j) {
        return std::string(target->name) + "[" + std::to_string(i) + "] ← " +
               std::string(source->name) + "[" + std::to_string(j) + "]";
    };
    auto ends = pair(to.left, from.left) + ", " + pair(to.right, from.right);
    return {{"KL-RTL-031",
             right.sourceRange.start(),
             report.local("Unpacked array elements map in declaration order. Check both ends. ",
                          "unpacked 配列は宣言の左端から順に対応します。両端を確認してください。") +
                 ends,
             {{"source", source->name},
              {"sourceRange", {from.left, from.right}},
              {"target", target->name},
              {"targetRange", {to.left, to.right}}},
             {{source->location, report.local("source declaration", "代入元の宣言")},
              {target->location, report.local("target declaration", "代入先の宣言")}},
             right.sourceRange.end()}};
}

// Compare the *bound* width of the addition against the original operand widths.
// A comparison can widen the sum. A concatenation isolates it from the target.
// Restrict the bound to two plain unsigned values. Casts and masks can already
// make the actual maximum smaller than the full range of their types.
bitwidth_t unsignedWidth(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    if ((value.kind != ExpressionKind::NamedValue && value.kind != ExpressionKind::MemberAccess) ||
        !value.type->isSimpleBitVector() || value.type->isSigned())
        return 0;
    auto sym = value.getSymbolReference();
    if (!sym || (sym->kind != SymbolKind::Variable && sym->kind != SymbolKind::Net &&
                 sym->kind != SymbolKind::ClassProperty && sym->kind != SymbolKind::FormalArgument))
        return 0;
    return value.type->getBitWidth();
}

Json carryEvidence(const BinaryExpression &sum) {
    if (sum.op != BinaryOperator::Add || !sum.type->isIntegral() || sum.type->isSigned())
        return nullptr;
    auto lhs = unsignedWidth(sum.left()), rhs = unsignedWidth(sum.right());
    auto width = sum.type->getBitWidth(), needed = std::max(lhs, rhs) + 1;
    if (!lhs || !rhs || width >= needed)
        return nullptr;
    return {
        {"leftWidth", lhs}, {"rightWidth", rhs}, {"sumWidth", width}, {"requiredWidth", needed}};
}

AdviceList inspectIsolatedSum(const Expression &left, const ConcatenationExpression &concat,
                              const Report &report) {
    if (!left.type->isSimpleBitVector() || !concat.type->isIntegral() ||
        concat.operands().size() != 1 || left.type->getBitWidth() <= concat.type->getBitWidth())
        return {};
    auto sum = concat.operands()[0]->unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!sum)
        return {};
    auto evidence = carryEvidence(*sum);
    if (evidence.is_null())
        return {};
    auto width = sum->type->getBitWidth(), target = left.type->getBitWidth();
    evidence["fromWidth"] = width;
    evidence["toWidth"] = target;
    auto text =
        report.local("The sum inside braces uses ", "連結内の加算は ") + std::to_string(width) +
        report.local(" bits before extension to ", " ビットで完了し、") + std::to_string(target) +
        report.local(" bits. For the carry, widen an operand or assign the sum directly.",
                     " ビットへの拡張はその後です。桁上がりを残すには、加算前に幅を広げるか"
                     "連結せずに代入してください。");
    return {{"KL-RTL-032",
             concat.sourceRange.start(),
             std::move(text),
             std::move(evidence),
             {{sum->opRange.start(), report.local("addition", "加算")},
              {left.sourceRange.start(), report.local("wider target", "幅の広い代入先")}},
             concat.sourceRange.end()}};
}
} // namespace

AdviceList inspectArrayAndCarry(const AssignmentExpression &expr, const Report &report) {
    if (expr.isCompound() || expr.isLValueArg())
        return {};
    const auto &right = expr.right().unwrapImplicitConversions();
    if (report.opts.enabled("KL-RTL-031") && right.kind == ExpressionKind::NamedValue)
        return inspectArrayOrder(expr.left(), right, report);
    if (report.opts.enabled("KL-RTL-032"))
        if (auto concat = right.as_if<ConcatenationExpression>())
            return inspectIsolatedSum(expr.left(), *concat, report);
    return {};
}

AdviceList inspectConstraintSum(const BinaryExpression &expr, const Report &report) {
    if ((!OpInfo::isRelational(expr.op) && expr.op != BinaryOperator::Equality &&
         expr.op != BinaryOperator::Inequality) ||
        !expr.left().type->isIntegral() || !expr.right().type->isIntegral())
        return {};
    AdviceList result;
    for (auto side : {&expr.left(), &expr.right()}) {
        auto sum = side->unwrapImplicitConversions().as_if<BinaryExpression>();
        if (!sum)
            continue;
        auto evidence = carryEvidence(*sum);
        if (evidence.is_null())
            continue;
        evidence["operator"] = OpInfo::getText(expr.op);
        evidence["side"] = side == &expr.left() ? "left" : "right";
        auto width = sum->type->getBitWidth();
        auto text =
            report.local("This constraint compares a ", "制約の比較に使う和は ") +
            std::to_string(width) +
            report.local("-bit sum that can wrap. To keep every carry, use at least ",
                         " ビットで桁上がりを失う場合があります。全ての和を表すには加算幅を ") +
            std::to_string(width + 1) +
            report.local(" bits for the addition.", " ビット以上にしてください。");
        result.push_back(
            {"KL-RAND-004",
             sum->opRange.start(),
             std::move(text),
             std::move(evidence),
             {{expr.opRange.start(), report.local("constraint comparison", "制約内の比較")},
              {sum->left().sourceRange.start(), report.local("left addend", "加算の左辺")},
              {sum->right().sourceRange.start(), report.local("right addend", "加算の右辺")}},
             sum->opRange.end()});
    }
    return result;
}

AdviceList inspectDist(const DistExpression &expr, const Report &report) {
    // Weights are not necessarily folded during elaboration. Use a symbol on
    // the distributed side to supply the compilation for non-caching evaluation.
    const Symbol *anchor = nullptr;
    expr.left().visitSymbolReferences([&](const Expression &, const Symbol &sym) {
        if (!anchor && sym.getParentScope())
            anchor = &sym;
    });
    if (!anchor)
        return {};
    AdviceList result;
    auto check = [&](const DistExpression::DistWeight &weight) {
        const auto &value = *weight.expr;
        if (!value.type->isIntegral() || !value.type->isSigned())
            return;
        EvalContext ctx(*anchor);
        auto constant = value.eval(ctx);
        if (!constant.isInteger() || constant.hasUnknown() || !constant.integer().isNegative())
            return;
        auto &bits = constant.integer();
        auto width = bits.getBitWidth();
        bits.setSigned(false);
        Json evidence = {
            {"width", width},
            {"operator", weight.kind == DistExpression::DistWeight::PerValue ? ":=" : ":/"}};
        std::string text = report.local("dist reads this negative weight as an unsigned ",
                                        "dist はこの負の重みを ") +
                           std::to_string(width) +
                           report.local("-bit value", " ビットの符号なし値として扱います");
        // Bound decimal rendering even for very wide parameters.
        if (width <= 1024) {
            auto number = bits.toString(LiteralBase::Decimal, false);
            evidence["unsignedValue"] = number;
            text += " (" + number + ")";
        }
        text += report.local(". To exclude this item, consider weight 0.",
                             "。この項目を除外する意図なら重み 0 を検討してください。");
        result.push_back({"KL-RAND-003",
                          value.sourceRange.start(),
                          std::move(text),
                          std::move(evidence),
                          {{expr.left().sourceRange.start(),
                            report.local("distributed expression", "分布の対象")}},
                          value.sourceRange.end()});
    };
    for (const auto &item : expr.items())
        if (item.weight)
            check(*item.weight);
    if (auto weight = expr.defaultWeight())
        check(*weight);
    return result;
}
} // namespace kl
