// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "template_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const AssignmentExpression *maskWrite(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto assign = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
    if (!assign || !assign->isBlocking() || assign->isCompound() || assign->timingControl ||
        assign->left().kind != ExpressionKind::NamedValue)
        return nullptr;
    return assign;
}

std::optional<uint64_t> knownValue(const Expression &expr, const Symbol &scope) {
    EvalContext ctx(scope);
    auto value = expr.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer().as<uint64_t>();
}
} // namespace

AdviceList inspectLaneTable(const CaseStatement &stmt, const Report &report) {
    // A remainder of zero uses every lane. Require one entry for every
    // other remainder and a full-width default to infer the intended mask.
    auto &selector = stmt.expr.unwrapImplicitConversions();
    if (stmt.condition != CaseStatementCondition::Normal || !stmt.defaultCase ||
        selector.kind != ExpressionKind::NamedValue || !selector.type->isSimpleBitVector() ||
        selector.type->isSigned())
        return {};
    auto bits = selector.type->getBitWidth();
    auto count = selector.getSymbolReference();
    if (bits < 2 || bits > 6 || !count ||
        (count->kind != SymbolKind::Variable && count->kind != SymbolKind::Net))
        return {};
    auto width = 1u << bits;
    if (stmt.items.size() != width - 1)
        return {};
    auto fallback = maskWrite(*stmt.defaultCase);
    if (!fallback)
        return {};
    auto mask = fallback->left().getSymbolReference();
    auto &type = *fallback->left().type;
    if (!mask || mask->kind != SymbolKind::Variable || !type.isSimpleBitVector() ||
        type.isSigned() || !type.isFourState() || type.getBitWidth() != width ||
        knownValue(fallback->right(), *mask) != (~uint64_t{0} >> (64 - width)))
        return {};

    uint64_t seen = 0;
    AdviceList result;
    for (auto &item : stmt.items) {
        if (item.expressions.size() != 1)
            return {};
        auto label = item.expressions.front();
        auto n = knownValue(*label, *count);
        if (!n || !*n || *n >= width)
            return {};
        auto bit = uint64_t{1} << *n;
        if (seen & bit)
            return {};
        seen |= bit;
        auto write = maskWrite(*item.stmt);
        if (!write || write->left().getSymbolReference() != mask)
            return {};
        auto actual = knownValue(write->right(), *mask);
        if (!actual)
            return {};
        auto expected = bit - 1;
        if (*actual == expected)
            continue;
        if (!result.empty())
            return {};
        auto site = write->right().sourceRange;
        auto message = report.local("Only this entry breaks the mask pattern. Check whether "
                                    "to enable only the low ",
                                    "この項目だけマスクの並びが異なります。下位 ") +
                       std::to_string(*n) +
                       report.local(" lanes.", " レーンだけを有効にするか確認してください。");
        result.push_back({"KL-RTL-045",
                          site.start(),
                          std::move(message),
                          {{"selector", count->name},
                           {"mask", mask->name},
                           {"width", width},
                           {"itemValue", *n},
                           {"expectedMask", expected},
                           {"actualMask", *actual}},
                          {{label->sourceRange.start(), report.local("lane count", "レーン数")},
                           {fallback->right().sourceRange.start(),
                            report.local("full mask", "全レーン有効のマスク")}},
                          site.end()});
    }
    return result;
}
} // namespace kl
