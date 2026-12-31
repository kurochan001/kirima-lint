// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ddr.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
const Symbol *packedBus(const Expression &expr) {
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isSimpleBitVector() ||
        expr.type->isSigned() || !expr.type->getFixedRange().isDescending())
        return nullptr;
    auto sym = expr.getSymbolReference();
    return sym && (sym->kind == SymbolKind::Variable || sym->kind == SymbolKind::Net) ? sym
                                                                                      : nullptr;
}

std::optional<int32_t> knownIndex(const Expression &expr, const Symbol &bus) {
    EvalContext context(bus);
    auto value = expr.eval(context);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer().as<int32_t>();
}

// A generate-loop index resolves to an implicit localparam. Preserve the
// multiplication so the stride remains visible even for iterations 0 and 1.
bool hasStride(const Expression &factor, const Expression &index, const Symbol &bus,
               int32_t stride) {
    auto &name = index.unwrapImplicitConversions();
    auto symbol = name.kind == ExpressionKind::NamedValue ? name.getSymbolReference() : nullptr;
    if (!symbol || !name.type->isIntegral() ||
        (symbol->kind != SymbolKind::Variable && symbol->kind != SymbolKind::Net &&
         symbol->kind != SymbolKind::Parameter))
        return false;
    return knownIndex(factor, bus) == stride;
}

const Symbol *shortLane(const RangeSelectExpression &slice, int32_t stride) {
    if (slice.getSelectionKind() != RangeSelectionKind::IndexedUp)
        return nullptr;
    auto bus = packedBus(slice.value());
    if (!bus)
        return nullptr;
    auto range = slice.value().type->getFixedRange();
    if (range.right != 0 || range.width() % stride != 0)
        return nullptr;
    auto base = slice.left().unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!base || base->op != BinaryOperator::Multiply)
        return nullptr;
    if (!hasStride(base->left(), base->right(), *bus, stride) &&
        !hasStride(base->right(), base->left(), *bus, stride))
        return nullptr;
    if (auto pos = knownIndex(slice.left(), *bus);
        pos && (*pos < 0 || *pos > range.left - stride + 1))
        return nullptr;
    return bus;
}

std::optional<ConstantRange> simpleRange(const RangeSelectExpression &slice, const Symbol &bus) {
    if (slice.getSelectionKind() != RangeSelectionKind::Simple || packedBus(slice.value()) != &bus)
        return {};
    auto high = knownIndex(slice.left(), bus);
    auto low = knownIndex(slice.right(), bus);
    auto range = slice.value().type->getFixedRange();
    if (!high || !low || *high < *low || !range.containsPoint(*high) || !range.containsPoint(*low))
        return {};
    return ConstantRange{*high, *low};
}
} // namespace

AdviceList inspectDdrComparison(const BinaryExpression &expr, const Report &report) {
    using Op = BinaryOperator;
    if (expr.op != Op::Equality && expr.op != Op::Inequality && expr.op != Op::CaseEquality &&
        expr.op != Op::CaseInequality)
        return {};
    auto left = expr.left().unwrapImplicitConversions().as_if<RangeSelectExpression>();
    auto right = expr.right().unwrapImplicitConversions().as_if<RangeSelectExpression>();
    if (!left || !right || !left->type->isIntegral() || !right->type->isIntegral() ||
        left->type->getBitWidth() != right->type->getBitWidth())
        return {};

    auto width = int32_t(left->type->getBitWidth());
    auto a = shortLane(*left, width + 1);
    auto b = shortLane(*right, width + 1);
    if (!a || !b || (a == b && left->left().isEquivalentTo(right->left())))
        return {};

    auto site = left->right().sourceRange;
    return {
        {"KL-RTL-039",
         site.start(),
         report.local("Both slices advance by ", "両方の部分選択で開始位置が ") +
             std::to_string(width + 1) +
             report.local(" bits but compare only ", " ビット刻みですが、比較するのは ") +
             std::to_string(width) +
             report.local(" bits. Check whether the top bit of each field should participate.",
                          " ビットです。各フィールドの最上位ビットも比較するか確認してください。"),
         {{"left", a->name},
          {"right", b->name},
          {"stride", width + 1},
          {"comparedWidth", width},
          {"omittedOffset", width}},
         {{right->right().sourceRange.start(), report.local("other width", "もう一方の幅")},
          {expr.opRange.start(), report.local("comparison", "比較演算子")}},
         site.end()}};
}

AdviceList inspectDdrConcat(const ConcatenationExpression &expr, const Report &report) {
    auto ops = expr.operands();
    if (ops.size() != 4 || !expr.type->isIntegral())
        return {};
    auto top = ops[0]->as_if<RangeSelectExpression>();
    auto lower = ops[1]->as_if<ElementSelectExpression>();
    auto higher = ops[2]->as_if<ElementSelectExpression>();
    auto bottom = ops[3]->as_if<RangeSelectExpression>();
    if (!top || !lower || !higher || !bottom)
        return {};
    auto bus = packedBus(lower->value());
    if (!bus || packedBus(higher->value()) != bus)
        return {};
    auto a = simpleRange(*top, *bus);
    auto b = simpleRange(*bottom, *bus);
    auto lo = knownIndex(lower->selector(), *bus);
    auto hi = knownIndex(higher->selector(), *bus);
    // Only the two middle bits may differ from a contiguous descending slice.
    if (!a || !b || !lo || !hi || int64_t(*lo) + 1 != *hi || int64_t(*hi) + 1 != a->right ||
        int64_t(b->left) + 1 != *lo)
        return {};
    auto site = lower->sourceRange;
    return {
        {"KL-RTL-040",
         site.start(),
         report.local("This concatenation swaps adjacent bits ", "この連結では隣り合うビット ") +
             std::to_string(*lo) + report.local(" and ", " と ") + std::to_string(*hi) +
             report.local(" within an otherwise descending slice. Check the intended mapping.",
                          " だけが降順の並びと逆です。意図した割り当てか確認してください。"),
         {{"signal", bus->name},
          {"msb", a->left},
          {"lsb", b->right},
          {"firstIndex", *lo},
          {"secondIndex", *hi}},
         {{higher->sourceRange.start(), report.local("other swapped bit", "入れ替わるビット")},
          {bus->location, report.local("bus declaration", "信号の宣言")}},
         site.end()}};
}
} // namespace kl
