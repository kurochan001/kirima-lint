// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "template_checks.h"
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
using Op = BinaryOperator;
using Concat = ConcatenationExpression;

bool zeroPad(const Expression &expr) {
    auto literal = expr.as_if<IntegerLiteral>();
    if (!literal)
        return false;
    auto bits = literal->getValue();
    return !bits.hasUnknown() && bits.countOnes() == 0;
}

// Accept a packed field selected from an array of queue addresses too.
const Symbol *field(const Expression &expr) {
    if (!expr.type->isSimpleBitVector() || expr.type->isSigned() || expr.type->getBitWidth() < 2)
        return nullptr;
    auto select = expr.as_if<ElementSelectExpression>();
    const auto &base = select ? select->value() : expr;
    auto s = base.kind == ExpressionKind::NamedValue ? base.getSymbolReference() : nullptr;
    return s && (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net) ? s : nullptr;
}

// A carry bit on the wider addend and a narrower, zero-extended count.
// Keep the operands in their declared widths. A truncated sum or a
// different arithmetic expression need not have the same endpoint.
const Expression *extended(const Expression &expr, unsigned width) {
    auto concat = expr.as_if<Concat>();
    if (!concat || expr.type->getBitWidth() != width || concat->operands().size() != 2)
        return nullptr;
    auto parts = concat->operands();
    return zeroPad(*parts[0]) && field(*parts[1]) ? parts[1] : nullptr;
}

struct Sum {
    const BinaryExpression *addition;
    unsigned lengthBits;
};
using Sums = std::map<const Symbol *, Sum>;

void recordSum(Sums &sums, const AssignmentExpression &assign) {
    auto &lhs = assign.left();
    auto s = lhs.kind == ExpressionKind::NamedValue ? field(lhs) : nullptr;
    auto add = assign.right().as_if<BinaryExpression>();
    if (!s || s->kind != SymbolKind::Variable || !add || add->op != Op::Add)
        return;
    auto width = lhs.type->getBitWidth();
    auto a = extended(add->left(), width);
    auto b = extended(add->right(), width);
    if (!a || !b || field(*a) == field(*b))
        return;
    auto base = a->type->getBitWidth(), length = b->type->getBitWidth();
    if (base < length)
        std::swap(base, length);
    if (base + 1 == width && length < base)
        sums.emplace(s, Sum{add, length});
}

void checkLimit(AdviceList &result, const Expression &expr, const Sums &sums,
                const Report &report) {
    auto op = expr.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!op)
        return;
    if (op->op == Op::LogicalOr || op->op == Op::LogicalAnd) {
        checkLimit(result, op->left(), sums, report);
        checkLimit(result, op->right(), sums, report);
        return;
    }
    bool reverse = op->op == Op::LessThanEqual;
    if (!reverse && op->op != Op::GreaterThanEqual)
        return;
    auto &value = reverse ? op->right() : op->left();
    auto limit =
        (reverse ? op->left() : op->right()).unwrapImplicitConversions().as_if<IntegerLiteral>();
    if (!limit || value.kind != ExpressionKind::NamedValue)
        return;
    auto it = sums.find(value.getSymbolReference());
    if (it == sums.end())
        return;
    auto bits = limit->getValue();
    auto width = value.type->getBitWidth();
    if (bits.hasUnknown() || bits.countOnes() != 1 || bits.getActiveBits() != width)
        return;
    result.push_back(
        {"KL-RTL-047",
         op->opRange.start(),
         report.local("Equality at the address-space boundary satisfies this test. If the sum "
                      "is an exclusive end, the last byte still fits. Check the equality case.",
                      "アドレス空間の境界と等しい場合も条件が成立します。和が末尾の次のアドレス"
                      "なら最終バイトは範囲内です。等号の扱いを確認してください。"),
         {{"sum", it->first->name},
          {"addressBits", width - 1},
          {"lengthBits", it->second.lengthBits},
          {"operator", OpInfo::getText(op->op)}},
         {{it->second.addition->opRange.start(), report.local("extended sum", "拡張した加算")},
          {limit->sourceRange.start(), report.local("boundary", "境界値")}},
         op->opRange.end()});
}
} // namespace

AdviceList inspectAddressOr(const BinaryExpression &expr, const Report &report) {
    if (expr.op != Op::BinaryOr)
        return {};
    auto base = expr.left().as_if<Concat>(), offset = expr.right().as_if<Concat>();
    if (!base || !offset || base->type->getBitWidth() != offset->type->getBitWidth())
        return {};
    if (base->operands().size() == 3)
        std::swap(base, offset);
    auto a = base->operands(), b = offset->operands();
    if (a.size() != 2 || b.size() != 3 || !zeroPad(*a[1]) || !zeroPad(*b[0]) || !zeroPad(*b[2]))
        return {};
    auto origin = field(*a[0]), index = field(*b[1]);
    auto low = a[1]->type->getBitWidth();
    if (!origin || !index || origin == index || b[2]->type->getBitWidth() != low)
        return {};
    return {
        {"KL-RTL-046",
         expr.opRange.start(),
         report.local("The aligned fields overlap. OR cannot propagate a carry when both set "
                      "the same bit. Check whether the offset should be added.",
                      "下位にゼロを付けたフィールドの位置が重なります。両方の同じビットが "
                      "1 でも OR では桁上がりしません。オフセットを加算するか確認してください。"),
         {{"base", origin->name},
          {"offset", index->name},
          {"overlapLsb", low},
          {"overlapMsb", low + b[1]->type->getBitWidth() - 1}},
         {{a[0]->sourceRange.start(), report.local("wider field", "幅の広いフィールド")},
          {b[1]->sourceRange.start(), report.local("narrower field", "幅の狭いフィールド")}},
         expr.opRange.end()}};
}

AdviceList inspectEndBoundary(const InstanceBodySymbol &body, const Report &report) {
    Sums sums;
    std::vector<const Expression *> uses;
    for (auto &assign : body.membersOfType<ContinuousAssignSymbol>()) {
        auto expr = assign.getAssignment().as_if<AssignmentExpression>();
        if (!expr || assign.getDelay())
            continue;
        recordSum(sums, *expr);
        uses.push_back(&expr->right());
    }
    AdviceList result;
    if (!sums.empty())
        for (auto use : uses)
            checkLimit(result, *use, sums, report);
    return result;
}
} // namespace kl
