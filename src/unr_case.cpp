// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "unr.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/types/Type.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::optional<Advice> checkBit(const CaseStatement::ItemGroup &item, const Symbol &selector,
                               uint64_t value, const Report &report) {
    // Only a direct if can use the case match as a fact about the current
    // value. Even one intervening blocking assignment could invalidate it.
    auto branch = sequenceBody(*item.stmt).as_if<ConditionalStatement>();
    if (!branch || branch->conditions.size() != 1 || branch->conditions.front().pattern)
        return {};
    const auto &test = branch->conditions.front().expr->unwrapImplicitConversions();
    auto neg = test.as_if<UnaryExpression>();
    if (neg && neg->op != UnaryOperator::LogicalNot)
        return {};
    auto bit =
        (neg ? neg->operand().unwrapImplicitConversions() : test).as_if<ElementSelectExpression>();
    if (!bit || bit->value().kind != ExpressionKind::NamedValue ||
        bit->value().getSymbolReference() != &selector || !bit->value().type->isSimpleBitVector())
        return {};
    auto index = bit->selector().getConstant();
    if (!index || !index->isInteger() || index->hasUnknown())
        return {};
    auto position = index->integer().as<int32_t>();
    auto range = bit->value().type->getFixedRange();
    if (!position || !range.containsPoint(*position))
        return {};
    const bool set = (value >> range.translateIndex(*position)) & 1;
    const bool taken = set != (neg != nullptr);
    auto text = report.local("This case item fixes ", "この case 項目では ") +
                std::string(selector.name) + "[" + std::to_string(*position) + "]" +
                report.local(" at ", " が ") + (set ? "1" : "0") +
                (taken ? report.local(". The false branch cannot be taken here.",
                                      " に決まるため、この条件の偽側は通りません。")
                       : report.local(". The true branch cannot be taken here.",
                                      " に決まるため、この条件の真側は通りません。"));
    return Advice{"KL-RTL-034",
                  test.sourceRange.start(),
                  std::move(text),
                  {{"selector", selector.name},
                   {"itemValue", value},
                   {"index", *position},
                   {"bitValue", set ? 1 : 0},
                   {"unreachableBranch", taken ? "false" : "true"}},
                  {{item.expressions.front()->sourceRange.start(),
                    report.local("matching case value", "一致する case の値")}},
                  test.sourceRange.end()};
}

// A default that only exists to complete the spelling needs no review.
std::optional<SourceRange> defaultSite(const CaseStatement &stmt) {
    if (!stmt.defaultCase || !stmt.syntax)
        return {};
    const auto &body = sequenceBody(*stmt.defaultCase);
    auto list = body.as_if<StatementList>();
    if (body.kind == StatementKind::Empty || (list && list->list.empty()))
        return {};
    if (auto node = stmt.syntax->as_if<syntax::CaseStatementSyntax>()) {
        for (auto item : node->items) {
            if (auto fallback = item->as_if<syntax::DefaultCaseItemSyntax>())
                return fallback->defaultKeyword.range();
        }
    }
    return {};
}
} // namespace

AdviceList inspectUnrCase(const CaseStatement &stmt, const Report &report) {
    const auto &expr = stmt.expr.unwrapImplicitConversions();
    if (stmt.condition != CaseStatementCondition::Normal ||
        expr.kind != ExpressionKind::NamedValue ||
        (!expr.type->isSimpleBitVector() && !expr.type->isEnum()) || !stmt.expr.type->isIntegral())
        return {};
    auto selector = expr.getSymbolReference();
    if (!selector || (selector->kind != SymbolKind::Variable && selector->kind != SymbolKind::Net))
        return {};
    auto width = expr.type->getBitWidth();
    auto comparison = stmt.expr.type->getBitWidth();
    if (width == 0 || width > comparison || comparison > 64 ||
        (comparison != width && expr.type->isSigned()))
        return {};
    const bool bits = report.opts.enabled("KL-RTL-034");
    auto site = report.opts.enabled("KL-RTL-033") && expr.type->isFourState() && width < 64
                    ? defaultSite(stmt)
                    : std::nullopt;
    if (!site && !bits)
        return {};

    // Count distinct elaborated bit patterns, not enum members or item groups.
    // Skip dynamic labels (possible side effects), X/Z labels and widened
    // constants outside the original selector's range.
    std::set<uint64_t> values;
    AdviceList result;
    for (auto &item : stmt.items) {
        for (auto label : item.expressions) {
            EvalContext context(*selector);
            auto constant = label->eval(context);
            if (!constant.isInteger() || constant.hasUnknown() ||
                constant.integer().getBitWidth() != comparison)
                return {};
            constant.integer().setSigned(false);
            auto value = constant.integer().as<uint64_t>();
            if (!value || (width < 64 && *value >> width) || !values.insert(*value).second)
                return {};
            if (bits && item.expressions.size() == 1) {
                if (auto advice = checkBit(item, *selector, *value, report))
                    result.push_back(std::move(*advice));
            }
        }
    }
    if (site && values.size() == (uint64_t{1} << width)) {
        result.push_back(
            {"KL-RTL-033",
             site->start(),
             report.local("Every binary value has a case item. Only X or Z in the "
                          "selector can reach default. Review four-state coverage "
                          "before excluding this branch.",
                          "すべての 2 値の組み合わせが case 項目にあります。"
                          "default に入るのは選択値に X/Z がある場合だけです。"
                          "除外する前に 4 値でのカバレッジを確認してください。"),
             {{"selector", selector->name}, {"width", width}, {"binaryValues", values.size()}},
             {{expr.sourceRange.start(), report.local("case selector", "case の選択式")}},
             site->end()});
    }
    return result;
}
} // namespace kl
