// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "uvm_contracts.h"
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// A scalar name, literal or user-defined call can be an intentional bit mask.
// Require an operator or system function that specifically returns a truth value.
std::string_view predicateName(const Expression &expr) {
    if (!expr.type->isIntegral() || expr.type->getBitWidth() != 1 || expr.type->isSigned())
        return {};
    if (auto unary = expr.as_if<UnaryExpression>(); unary && unary->op == UnaryOperator::LogicalNot)
        return "!";
    if (auto cmp = expr.as_if<BinaryExpression>(); cmp && OpInfo::isComparison(cmp->op))
        return OpInfo::getText(cmp->op);
    if (auto call = expr.as_if<CallExpression>(); call && call->isSystemCall()) {
        auto name = call->getSubroutineName();
        if (name == "$onehot" || name == "$onehot0" || name == "$isunknown")
            return name;
    }
    return {};
}
} // namespace

std::optional<Advice> inspectBooleanGuard(const Expression &condition, const Report &report) {
    auto op = condition.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!op || op->op != BinaryOperator::BinaryAnd)
        return {};

    auto &left = op->left().unwrapImplicitConversions();
    auto &right = op->right().unwrapImplicitConversions();
    const bool vectorFirst = left.kind == ExpressionKind::NamedValue;
    auto &vector = vectorFirst ? left : right;
    auto &predicate = vectorFirst ? right : left;
    if (vector.kind != ExpressionKind::NamedValue || !vector.type->isSimpleBitVector() ||
        vector.type->isSigned() || vector.type->getBitWidth() < 2)
        return {};
    auto symbol = vector.getSymbolReference();
    if (!symbol ||
        (symbol->kind != SymbolKind::Variable && symbol->kind != SymbolKind::Net &&
         symbol->kind != SymbolKind::FormalArgument && symbol->kind != SymbolKind::ClassProperty))
        return {};
    auto name = predicateName(predicate);
    if (name.empty())
        return {};

    // The LSB is always the right bound, including ascending and offset ranges.
    auto lsb = vector.type->getFixedRange().right;
    auto bit = std::string(symbol->name) + "[" + std::to_string(lsb) + "]";
    auto message =
        report.local("Bitwise & with this one-bit predicate tests only ",
                     "1 ビットの真偽値とのビット単位の & では、") +
        bit +
        report.local(". Use && for a nonzero test or select the intended bit explicitly.",
                     " だけが条件に効きます。非ゼロ判定には && を使い、"
                     "特定のビットを調べる場合は添字を明示してください。");
    return Advice{
        "KL-TB-013",
        op->opRange.start(),
        std::move(message),
        {{"signal", symbol->name},
         {"width", vector.type->getBitWidth()},
         {"lsbIndex", lsb},
         {"predicate", name},
         {"predicateSide", vectorFirst ? "right" : "left"}},
        {{symbol->location, report.local("vector declaration", "ベクタの宣言")},
         {predicate.sourceRange.start(), report.local("one-bit predicate", "1 ビットの真偽値")}},
        op->opRange.end()};
}
} // namespace kl
