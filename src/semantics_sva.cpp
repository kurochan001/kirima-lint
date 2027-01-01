// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "semantics.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
struct Unbounded {
    std::string text;
    SourceRange range;
};

// Look through named sequences and properties, clocks and first_match.
const AssertionExpr &unwrap(const AssertionExpr &expr) {
    if (auto clocked = expr.as_if<ClockingAssertionExpr>())
        return unwrap(clocked->expr);
    if (auto disable = expr.as_if<DisableIffAssertionExpr>())
        return unwrap(disable->expr);
    if (auto first = expr.as_if<FirstMatchAssertionExpr>(); first && first->matchItems.empty())
        return unwrap(first->seq);
    if (auto simple = expr.as_if<SimpleAssertionExpr>(); simple && !simple->repetition)
        if (auto named = simple->expr.as_if<AssertionInstanceExpression>();
            named && !named->isRecursiveProperty)
            return unwrap(named->body);
    return expr;
}

// The delay range covers only the text between the brackets.
SourceRange delaySpan(const SequenceConcatExpr &concat, SourceRange inner) {
    if (auto seq = concat.syntax ? concat.syntax->as_if<syntax::DelayedSequenceExprSyntax>()
                                 : nullptr)
        for (auto item : seq->elements)
            if (item->doubleHash.location() < inner.start() && item->closeBracket &&
                item->closeBracket.range().end() > inner.start())
                return {item->doubleHash.location(), item->closeBracket.range().end()};
    return inner;
}

// An unbounded delay can always match later, whatever follows it. A goto or
// nonconsecutive repetition can also wait forever, but a term after it can fail,
// so accept one only at the end. throughout and similar operators can fail too.
std::optional<Unbounded> findUnbounded(const AssertionExpr &expr, bool last = true) {
    auto &body = unwrap(expr);
    if (auto simple = body.as_if<SimpleAssertionExpr>(); last && simple && simple->repetition) {
        auto &rep = *simple->repetition;
        auto span = simple->syntax ? simple->syntax->sourceRange() : simple->expr.sourceRange;
        auto count = std::to_string(rep.range.min);
        if (rep.range.max != rep.range.min)
            count += ":" + (rep.range.max ? std::to_string(*rep.range.max) : std::string("$"));
        if (rep.kind == SequenceRepetition::GoTo)
            return Unbounded{"[->" + count + "]", span};
        if (rep.kind == SequenceRepetition::Nonconsecutive)
            return Unbounded{"[=" + count + "]", span};
    }
    if (auto concat = body.as_if<SequenceConcatExpr>()) {
        for (auto &item : concat->elements) {
            if (!item.delay.max)
                return Unbounded{"##[" + std::to_string(item.delay.min) + ":$]",
                                 delaySpan(*concat, item.delayRange)};
            if (auto inner = findUnbounded(*item.sequence, last && &item == &concat->elements.back()))
                return inner;
        }
    }
    return std::nullopt;
}
} // namespace

// IEEE 1800-2023 16.12.2. An assert property sequence without strong is weak. It
// fails only if a finite trace rules out every match. While a later match stays
// possible, a run that ends first reports no failure.
AdviceList inspectPendingSequence(const ConcurrentAssertionStatement &stmt, const Report &report) {
    if (stmt.assertionKind != AssertionKind::Assert)
        return {};
    auto body = &unwrap(stmt.propertySpec);
    std::string_view context = "property";
    while (auto implication = body->as_if<BinaryAssertionExpr>()) {
        if (implication->op != BinaryAssertionOperator::OverlappedImplication &&
            implication->op != BinaryAssertionOperator::NonOverlappedImplication)
            return {};
        context = "consequent";
        body = &unwrap(implication->right);
    }
    auto found = findUnbounded(*body);
    if (!found)
        return {};
    return {{"KL-SVA-021",
             found->range.start(),
             report.local("This sequence has no upper bound and is weak, so a missing match is not "
                          "reported as a failure. Add a bound, or use strong.",
                          "上限がなく weak として扱われるシーケンスのため、一致しなくても失敗として"
                          "報告されません。上限を設けるか、strong を使ってください。"),
             {{"operator", found->text}, {"strength", "weak"}, {"position", context}},
             {{stmt.sourceRange.start(), report.local("assertion", "アサーション")}},
             found->range.end()}};
}
} // namespace kl
