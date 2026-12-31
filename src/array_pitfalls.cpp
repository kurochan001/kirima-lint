// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "array_pitfalls.h"
#include <algorithm>
#include <bit>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

AdviceList inspectTraversal(const Expression &condition, const Report &report) {
    auto value = &condition.unwrapImplicitConversions();
    if (auto unary = value->as_if<UnaryExpression>();
        unary && unary->op == UnaryOperator::LogicalNot)
        value = &unary->operand().unwrapImplicitConversions();
    auto call = value->as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->arguments().size() != 2)
        return {};
    auto name = call->getSubroutineName();
    if (name != "first" && name != "last" && name != "next" && name != "prev")
        return {};
    const auto &array = *call->arguments()[0];
    const auto &key = *call->arguments()[1];
    auto index = array.type->getAssociativeIndexType();
    if (!index || !index->isIntegral() || !key.type->isIntegral() ||
        key.type->getBitWidth() >= index->getBitWidth())
        return {};
    Advice item{"KL-TB-011",
                key.sourceRange.start(),
                report.local("A truncated associative key can return -1, which tests true. "
                             "Use the index type or check for a return value of 1.",
                             "連想配列のキーが切り詰められたときの戻り値 -1 も真になります。"
                             "添字と同じ型で受けるか、戻り値が 1 か確認してください。"),
                {{"method", name},
                 {"indexWidth", index->getBitWidth()},
                 {"argumentWidth", key.type->getBitWidth()},
                 {"truncatedStatus", -1}},
                {},
                key.sourceRange.end()};
    if (auto s = array.getSymbolReference())
        item.related.emplace_back(s->location, report.local("array declaration", "連想配列の宣言"));
    if (auto s = key.getSymbolReference())
        item.related.emplace_back(s->location, report.local("key declaration", "キー変数の宣言"));
    return {std::move(item)};
}

namespace {
// Bits required for count * (2^width - 1). For width >= 32, count fits in
// 32 bits, so the leading bit is known without building a huge integer.
uint32_t sumBits(uint32_t width, uint32_t count) {
    if (width >= 32)
        return width + std::bit_width(count - 1);
    return uint32_t(std::bit_width(((uint64_t(1) << width) - 1) * count));
}
} // namespace

AdviceList inspectReduction(const Expression &expr, uint32_t contextWidth, bool constraint,
                            const Report &report) {
    auto call = expr.unwrapImplicitConversions().as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->getSubroutineName() != "sum" ||
        call->arguments().empty() || !call->type->isIntegral())
        return {};
    const auto &array = *call->arguments()[0];
    auto fixed = array.type->getCanonicalType().as_if<FixedSizeUnpackedArrayType>();
    if (!fixed || fixed->range.width() < 2 || !fixed->elementType.isIntegral() ||
        fixed->elementType.isSigned())
        return {};
    auto width = call->type->getBitWidth();
    if (!constraint && contextWidth <= width)
        return {};
    auto [iter, variable] =
        std::get<CallExpression::SystemCallInfo>(call->subroutine).getIteratorInfo();
    // A with-clause can change both the input domain and the accumulator.
    // Recognize a direct item, an unsigned select or a predicate, including
    // a widening cast around one of them. Avoid guessing arbitrary ranges.
    uint32_t termWidth = fixed->elementType.getBitWidth();
    if (iter) {
        auto term = &iter->unwrapImplicitConversions();
        if (auto cast = term->as_if<ConversionExpression>())
            term = &cast->operand().unwrapImplicitConversions();
        if (!term->type->isIntegral() || term->type->isSigned() || !variable)
            return {};
        auto predicate = term->as_if<BinaryExpression>();
        if (term->getSymbolReference() != variable &&
            !(predicate && OpInfo::isComparison(predicate->op)))
            return {};
        termWidth = std::min(term->type->getBitWidth(), width);
    }
    auto count = fixed->range.width();
    // A same-width (or narrowing) signed cast reinterprets the top bit.
    // A wider signed cast instead preserves the original unsigned range.
    const bool signedResult = call->type->isSigned();
    auto required = signedResult && width == termWidth
                        ? width + std::bit_width(count - 1)
                        : sumBits(termWidth, count) + unsigned(signedResult);
    if (width >= required)
        return {};
    auto message =
        report.local("sum() accumulates in ", "sum() の集約幅は ") + std::to_string(width) +
        report.local(" bits. The full sum can need ", " ビットです。合計の保持には最大 ") +
        std::to_string(required) +
        report.local(" bits. Widen each term inside with (...) before summing.",
                     " ビット必要です。加算前に with 内で各項を広げてください。");
    Advice item{"KL-TB-012",
                call->sourceRange.start(),
                std::move(message),
                {{"count", count},
                 {"termWidth", termWidth},
                 {"fromWidth", width},
                 {"toWidth", contextWidth},
                 {"requiredWidth", required},
                 {"constraint", constraint},
                 {"withClause", iter != nullptr}},
                {},
                invocationRange(*call).end()};
    if (auto s = array.getSymbolReference())
        item.related.emplace_back(s->location, report.local("array declaration", "配列の宣言"));
    if (iter)
        item.related.emplace_back(iter->sourceRange.start(),
                                  report.local("reduction term", "集約する項"));
    return {std::move(item)};
}
} // namespace kl
