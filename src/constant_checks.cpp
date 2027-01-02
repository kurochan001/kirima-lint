// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "constant_checks.h"
#include <algorithm>
#include <slang/ast/ASTContext.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::optional<SVInt> integerValue(const Expression &expr, const Scope &scope) {
    if (!expr.type->isIntegral())
        return {};
    EvalContext eval(ASTContext(scope, LookupLocation::max));
    auto value = expr.eval(eval);
    return value.isInteger() ? std::optional(value.integer()) : std::nullopt;
}

// IEEE 1800-2023 11.4.8 and 11.6.1. The bits at and above an index are all equal
// for every input. Extension gives zeros there, and ~ turns them into ones.
struct UpperBits {
    bitwidth_t from;
    bool one = false;
    const UnaryExpression *inverted = nullptr; // the operator that made the ones
};

std::optional<UpperBits> constantBits(const Expression &expr, const Scope &scope) {
    auto value = integerValue(expr, scope);
    if (!value || value->hasUnknown())
        return {};
    const auto ones = value->countLeadingOnes(), zeros = value->countLeadingZeros();
    return UpperBits{value->getBitWidth() - std::max(ones, zeros), ones > zeros, nullptr};
}

// Collect every value that ?: can select, also from a chain of them.
void addSelectable(const Expression &expr, const Scope &scope,
                   std::vector<const Expression *> &values) {
    auto choice = expr.as_if<ConditionalExpression>();
    if (!choice) {
        values.push_back(&expr);
        return;
    }
    const auto selected = choice->conditions.size() == 1 && !choice->conditions[0].pattern
                              ? constantCondition(*choice->conditions[0].expr, scope)
                              : std::nullopt;
    if (selected.value_or(true))
        addSelectable(choice->left(), scope, values);
    if (!selected.value_or(false))
        addSelectable(choice->right(), scope, values);
}

std::optional<UpperBits> upperBits(const Expression &expr, const Scope &scope,
                                   bool constants = true) {
    if (!expr.type->isIntegral())
        return {};
    const auto width = expr.type->getBitWidth();
    auto conv = expr.as_if<ConversionExpression>();
    if (conv && conv->operand().type->isIntegral()) {
        auto &operand = conv->operand();
        const auto from = operand.type->getBitWidth();
        // A conversion from the context extends with the sign of its result.
        const bool sign = conv->conversionKind == ConversionKind::Propagated
                              ? expr.type->isSigned()
                              : operand.type->isSigned();
        if (from == width)
            return upperBits(operand, scope, constants);
        if (from < width && !sign) {
            auto inner = upperBits(operand, scope, constants);
            return UpperBits{inner && !inner->one ? inner->from : from, false, nullptr};
        }
    }
    if (auto unary = expr.as_if<UnaryExpression>(); unary && unary->op == UnaryOperator::BitwiseNot)
        // The value of a full-width constant is not a result of the extension.
        if (auto bits = upperBits(unary->operand(), scope, false))
            return UpperBits{bits->from, !bits->one, bits->one ? nullptr : unary};
    auto binary = expr.as_if<BinaryExpression>();
    if (binary &&
        (binary->op == BinaryOperator::BinaryAnd || binary->op == BinaryOperator::BinaryOr ||
         binary->op == BinaryOperator::BinaryXor)) {
        const bool either = binary->op == BinaryOperator::BinaryOr;
        auto a = upperBits(binary->left(), scope, constants);
        auto b = upperBits(binary->right(), scope, constants);
        if (binary->op != BinaryOperator::BinaryXor) {
            // A one decides an OR and a zero decides an AND, whatever the other bit is.
            if (a && a->one == either && (!b || b->one != either || a->from <= b->from))
                return a;
            if (b && b->one == either)
                return b;
        }
        if (!a || !b)
            return {};
        const bool one = binary->op == BinaryOperator::BinaryXor ? a->one != b->one : a->one;
        return UpperBits{std::max(a->from, b->from), one,
                         one ? (a->inverted ? a->inverted : b->inverted) : nullptr};
    }
    if (expr.kind == ExpressionKind::ConditionalOp) {
        // An unknown condition merges the values, which keeps the bits they share (11.4.11).
        std::vector<const Expression *> values;
        addSelectable(expr, scope, values);
        std::optional<UpperBits> result;
        bool extended = false;
        for (auto value : values) {
            auto bits = upperBits(*value, scope, constants);
            extended |= bits.has_value();
            // One of the values can be a full-width constant, as in en ? cnt : 0.
            if (!bits)
                bits = constantBits(*value, scope);
            if (!bits || (result && result->one != bits->one))
                return {};
            if (result) {
                bits->from = std::max(bits->from, result->from);
                if (result->inverted)
                    bits->inverted = result->inverted;
            }
            result = bits;
        }
        return extended ? result : std::nullopt;
    }
    return constants ? constantBits(expr, scope) : std::nullopt;
}

std::optional<bool> decided(BinaryOperator op, bool leftIsGreater) {
    switch (op) {
    case BinaryOperator::Equality:
    case BinaryOperator::CaseEquality:
        return false;
    case BinaryOperator::Inequality:
    case BinaryOperator::CaseInequality:
        return true;
    case BinaryOperator::GreaterThan:
    case BinaryOperator::GreaterThanEqual:
        return leftIsGreater;
    case BinaryOperator::LessThan:
    case BinaryOperator::LessThanEqual:
        return !leftIsGreater;
    default:
        return {};
    }
}
} // namespace

AdviceList inspectWidenedNot(const BinaryExpression &expr, const Scope &scope,
                             const Report &report) {
    const auto &left = expr.left(), &right = expr.right();
    if (!decided(expr.op, true) || !left.type->isIntegral() || !right.type->isIntegral() ||
        left.type->getBitWidth() != right.type->getBitWidth())
        return {};
    auto a = upperBits(left, scope), b = upperBits(right, scope);
    const auto width = left.type->getBitWidth();
    if (!a || !b || a->one == b->one)
        return {};
    auto inverted = a->one ? a->inverted : b->inverted;
    if (!inverted)
        return {};
    const auto from = upperBits(inverted->operand(), scope, false)->from;
    // In a signed comparison, ones in the upper bits make the value negative.
    const bool isSigned = left.type->isSigned() && right.type->isSigned();
    const bool result = *decided(expr.op, a->one != isSigned);
    auto range = inverted->sourceRange;
    return {{"KL-RTL-070",
             range.start(),
             report.local("This ~ works at ", "この ~ は、値を ") + std::to_string(width) +
                 report.local(" bits after the operand is extended. The upper bits become 1, "
                              "so the comparison is always ",
                              " ビットに広げてから反転します。上位のビットが 1 になり、"
                              "比較は常に") +
                 (result ? report.local("true", "真") : report.local("false", "偽")) +
                 report.local(". Compare with a value of the same width.",
                              "です。同じ幅の値と比べてください。"),
             {{"operator", OpInfo::getText(expr.op)},
              {"operandWidth", from},
              {"comparisonWidth", width},
              {"result", result}},
             {{expr.opRange.start(), report.local("comparison", "比較")}},
             range.end()}};
}

namespace {
// Limits for the exact calculation. Wider results are left to slang.
constexpr bitwidth_t ExactWidth = 1024;
constexpr bitwidth_t ExactBits = 512;

// Calculate constant arithmetic again, without the width limit of IEEE 1800-2023 11.6.1.
struct ExactValue {
    const Scope &scope;
    std::vector<const Expression *> parts;             // operators in the calculation
    std::vector<const ParameterSymbol *> parameters{}; // named operands
    bool scaled = false;                               // has a product or a quotient

    static bool supports(BinaryOperator op) {
        switch (op) {
        case BinaryOperator::Add:
        case BinaryOperator::Subtract:
        case BinaryOperator::Multiply:
        case BinaryOperator::Divide:
        case BinaryOperator::Mod:
        case BinaryOperator::Power:
        case BinaryOperator::LogicalShiftLeft:
        case BinaryOperator::ArithmeticShiftLeft:
            return true;
        default:
            return false;
        }
    }

    std::optional<SVInt> leaf(const Expression &expr) {
        // An unsigned vector can be a mask, which loses its upper bits by design.
        if (!expr.type->isPredefinedInteger() && !expr.type->isSigned())
            return {};
        auto value = integerValue(expr, scope);
        if (!value || value->hasUnknown() || value->getBitWidth() > ExactBits)
            return {};
        auto named = expr.as_if<NamedValueExpression>();
        auto param = named ? named->symbol.as_if<ParameterSymbol>() : nullptr;
        if (param && std::find(parameters.begin(), parameters.end(), param) == parameters.end())
            parameters.push_back(param);
        auto result = value->extend(ExactWidth, value->isSigned());
        result.setSigned(true);
        return result;
    }

    std::optional<SVInt> visit(const Expression &expr) {
        auto &value = expr.unwrapImplicitConversions();
        auto binary = value.as_if<BinaryExpression>();
        if (!binary || !supports(binary->op))
            return leaf(value);
        parts.push_back(binary);
        auto left = visit(binary->left());
        if (!left)
            return {};
        const auto bits = left->getMinRepresentedBits();
        auto &operand = binary->right();
        switch (binary->op) {
        case BinaryOperator::Power:
        case BinaryOperator::LogicalShiftLeft:
        case BinaryOperator::ArithmeticShiftLeft: {
            // The right operand is self-determined, so it keeps its own width.
            auto count = leaf(operand.unwrapImplicitConversions());
            auto amount = count ? count->as<uint32_t>() : std::nullopt;
            const bool power = binary->op == BinaryOperator::Power;
            // slang reports a shift count that reaches the width of the left operand.
            if (!power && amount && *amount >= binary->type->getBitWidth())
                return {};
            if (!amount || *amount > ExactBits ||
                (power ? uint64_t(bits) * *amount : uint64_t(bits) + *amount) > ExactBits)
                return {};
            return power ? left->pow(*count) : left->shl(*amount);
        }
        default:
            break;
        }
        auto right = visit(operand);
        if (!right)
            return {};
        switch (binary->op) {
        case BinaryOperator::Add:
            return *left + *right;
        case BinaryOperator::Subtract:
            return *left - *right;
        case BinaryOperator::Multiply:
            scaled = true;
            if (bits + right->getMinRepresentedBits() > ExactBits)
                return {};
            return *left * *right;
        default:
            scaled = true;
            if (exactlyEqual(*right, SVInt(ExactWidth, 0, true)))
                return {};
            return binary->op == BinaryOperator::Divide ? *left / *right : *left % *right;
        }
    }
};
} // namespace

AdviceList inspectConstantOverflow(const BinaryExpression &expr, const Type *target,
                                   const Scope &scope, std::set<const Expression *> &checked,
                                   const Report &report) {
    if (checked.contains(&expr) || !ExactValue::supports(expr.op) || !expr.type->isIntegral() ||
        expr.type->getBitWidth() != 32)
        return {};
    ExactValue calculation{scope, {}};
    auto exact = calculation.visit(expr);
    auto actual = integerValue(expr, scope);
    if (!exact || !actual || actual->hasUnknown())
        return {};
    // The first part is this expression. Another instance can visit it again.
    checked.insert(calculation.parts.begin() + 1, calculation.parts.end());
    auto wide = actual->extend(ExactWidth, actual->isSigned());
    wide.setSigned(true);
    // A parameter difference can be negative. Unsigned arithmetic wraps there by design.
    if (exactlyEqual(*exact, wide) || (exact->isNegative() && !expr.type->isSigned()))
        return {};
    // Masks such as 2**32 - 1 and 1 << 31 keep all of their bits. So does a product
    // that is stored as an unsigned value or cut to fewer bits.
    auto bits = actual->extend(ExactWidth, false);
    bits.setSigned(true);
    const bool kept = target && target->isIntegral() && target->getBitWidth() <= 32 &&
                      (!target->isSigned() || target->getBitWidth() < 32);
    if (exactlyEqual(*exact, bits) && (!calculation.scaled || kept))
        return {};
    auto text = [](const SVInt &value) {
        return value.trunc(ExactBits + 1).toString(LiteralBase::Decimal, false, ExactWidth);
    };
    const auto wanted = text(*exact), result = text(wide);
    AdviceList::value_type item{
        "KL-RTL-071",
        expr.sourceRange.start(),
        report.local("This constant expression is calculated at 32 bits. The exact value is ",
                     "この定数式は 32 ビットで計算されます。正確な値は ") +
            wanted + report.local(", but the result is ", " ですが、結果は ") + result +
            report.local(". Give an operand a width that can hold the result.",
                         " になります。結果が収まる幅をオペランドに付けてください。"),
        {{"exactValue", wanted},
         {"value", result},
         {"width", 32},
         {"signed", expr.type->isSigned()}},
        {},
        expr.sourceRange.end()};
    for (auto param : calculation.parameters)
        item.related.emplace_back(param->location,
                                  report.local("operand declaration", "オペランドの宣言"));
    return {std::move(item)};
}

std::optional<bool> constantCondition(const Expression &expr, const Scope &scope) {
    auto value = integerValue(expr, scope);
    if (!value || value->hasUnknown())
        return {};
    return !exactlyEqual(*value, SVInt(value->getBitWidth(), 0, value->isSigned()));
}

namespace {
// IEEE 1800-2023 11.4.13 and 12.5.4. X and Z digits in the set are not compared.
void inspectMember(AdviceList &result, const Expression &member, const Expression &tested,
                   std::string_view construct, const Scope &scope, const Report &report) {
    if (member.kind == ExpressionKind::ValueRange)
        return;
    auto value = integerValue(member, scope);
    if (!value || !value->hasUnknown())
        return;
    auto &spelled = member.unwrapImplicitConversions();
    const auto width = value->getBitWidth(), unknown = value->countXs() + value->countZs();
    // ? is the usual way to write a mask. It has the value Z.
    if (value->countXs() == 0 && spelled.kind != ExpressionKind::UnbasedUnsizedIntegerLiteral)
        return;
    const bool all = unknown == width;
    result.push_back(
        {"KL-TB-055",
         spelled.sourceRange.start(),
         all ? report.local("X and Z in a set match any value, so this member always matches. "
                            "Use $isunknown to test for X or Z.",
                            "集合に書いた X や Z はどの値とも一致するため、この要素は常に"
                            "一致します。X や Z を調べるには $isunknown を使ってください。")
             : report.local("The X digits of this member are not compared. Write ? for ignored "
                            "digits, or use $isunknown to test for X.",
                            "集合に書いた X の桁は比較されません。無視する桁なら ? と書き、"
                            "X を調べるには $isunknown を使ってください。"),
         {{"construct", construct},
          {"matches", all ? "all" : "partial"},
          {"width", width},
          {"ignoredBits", unknown}},
         {{tested.sourceRange.start(), report.local("tested value", "調べる値")}},
         spelled.sourceRange.end()});
}
} // namespace

AdviceList inspectUnknownMembers(const InsideExpression &expr, const Scope &scope,
                                 const Report &report) {
    AdviceList result;
    for (auto member : expr.rangeList())
        inspectMember(result, *member, expr.left(), "inside", scope, report);
    return result;
}

AdviceList inspectUnknownMembers(const CaseStatement &stmt, const Scope &scope,
                                 const Report &report) {
    AdviceList result;
    if (stmt.condition == CaseStatementCondition::Inside)
        for (auto &item : stmt.items)
            for (auto member : item.expressions)
                inspectMember(result, *member, stmt.expr, "case inside", scope, report);
    return result;
}
} // namespace kl
