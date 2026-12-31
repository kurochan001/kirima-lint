// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ddr.h"
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Do not flag parameterized feature switches or inferred constants. A
// literal has to force the result of the complete decision, even with X/Z.
std::optional<bool> literal(const Expression &value) {
    if (auto number = value.as_if<IntegerLiteral>()) {
        if (!number->getValue().hasUnknown())
            return bool(number->getValue().reductionOr());
    } else if (auto bit = value.as_if<UnbasedUnsizedIntegerLiteral>()) {
        if (!bit->getLiteralValue().isUnknown())
            return bool(bit->getLiteralValue());
    }
    return {};
}

const Expression *forcedBy(const Expression &expr, BinaryOperator op) {
    const auto &value = expr.unwrapImplicitConversions();
    if (auto bin = value.as_if<BinaryExpression>(); bin && bin->op == op) {
        if (auto lhs = forcedBy(bin->left(), op))
            return lhs;
        return forcedBy(bin->right(), op);
    }
    if (literal(value) == (op == BinaryOperator::LogicalOr))
        return &value;
    return nullptr;
}
} // namespace

AdviceList inspectConstantDecision(const Expression &expr, bool isReturn, const Report &report) {
    const auto &value = expr.unwrapImplicitConversions();
    auto op = value.as_if<BinaryExpression>();
    const Expression *site;
    bool result = false;
    if (op && (op->op == BinaryOperator::LogicalAnd || op->op == BinaryOperator::LogicalOr)) {
        result = op->op == BinaryOperator::LogicalOr;
        site = forcedBy(value, op->op);
        if (!site)
            return {};
    } else {
        if (isReturn || literal(value) != false)
            return {};
        site = &value;
    }
    auto message =
        result
            ? report.local("A literal makes this testbench decision always true. Check which "
                           "conditions the test should enforce.",
                           "リテラルによって判定が常に真になります。テストで確認する条件を見直して"
                           "ください。")
            : report.local("A literal makes this testbench decision always false. Check for "
                           "a disabled test or monitor.",
                           "リテラルによって判定が常に偽になります。テストやモニターが無効になって"
                           "いないか確認してください。");
    Advice item{"KL-TB-017",
                site->sourceRange.start(),
                std::move(message),
                {{"context", isReturn ? "return" : "if"},
                 {"result", result},
                 {"operator", op ? OpInfo::getText(op->op) : "literal"}},
                {},
                site->sourceRange.end()};
    if (op)
        item.related.emplace_back(op->opRange.start(),
                                  report.local("logical operator", "論理演算子"));
    return {std::move(item)};
}
} // namespace kl
