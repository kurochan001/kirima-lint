// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "sva_formal.h"
#include <slang/ast/types/Type.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Limit the checks to one explicit clock and direct sequence terms. In
// particular, don't look through first_match or a named assertion instance.
bool simpleTerm(const AssertionExpr &expr) {
    auto term = expr.as_if<SimpleAssertionExpr>();
    return term && !term->isNullExpr && term->expr.type->isIntegral() &&
           term->expr.kind != ExpressionKind::AssertionInstance &&
           (!term->repetition || (term->repetition->kind == SequenceRepetition::Consecutive &&
                                  term->repetition->range.min > 0));
}

bool directSequence(const AssertionExpr &expr) {
    if (auto seq = expr.as_if<SequenceConcatExpr>()) {
        for (auto &element : seq->elements)
            if (!simpleTerm(*element.sequence))
                return false;
        return !seq->elements.empty();
    }
    return simpleTerm(expr);
}

// The bound delayRange can exclude ## and the brackets. Read the full
// operator span from syntax, but always use the elaborated bounds for values.
const syntax::SyntaxNode *sequenceSyntax(const AssertionExpr &expr) {
    auto node = expr.syntax;
    while (node) {
        if (auto parens = node->as_if<syntax::ParenthesizedSequenceExprSyntax>())
            node = parens->expr;
        else if (auto parens = node->as_if<syntax::ParenthesizedPropertyExprSyntax>())
            node = parens->expr;
        else if (auto prop = node->as_if<syntax::SimplePropertyExprSyntax>())
            node = prop->expr;
        else
            break;
    }
    return node;
}

struct TimingRange {
    SourceRange site;
    SequenceRange bounds;
    bool repetition = false;
};

std::optional<TimingRange> delayOf(const AssertionExpr &expr, bool leading) {
    auto seq = expr.as_if<SequenceConcatExpr>();
    if (!seq || seq->elements.empty())
        return {};
    auto node = sequenceSyntax(expr);
    auto syntax = node ? node->as_if<syntax::DelayedSequenceExprSyntax>() : nullptr;
    if (!syntax || syntax->elements.empty())
        return {};
    if (leading ? syntax->first != nullptr : !syntax->first || seq->elements.size() != 2)
        return {};
    // ##[+] and ##[*] have an operator in the brackets instead of a range.
    auto op = syntax->elements.front();
    if (!op->delayVal && !op->range && !op->op)
        return {};
    auto end = op->delayVal ? op->delayVal->sourceRange().end() : op->closeBracket.range().end();
    return TimingRange{{op->doubleHash.location(), end}, seq->elements[leading ? 0 : 1].delay};
}

std::optional<TimingRange> antecedentRange(const AssertionExpr &expr) {
    if (auto seq = expr.as_if<SimpleAssertionExpr>(); seq && seq->repetition) {
        auto node = sequenceSyntax(expr);
        auto syntax = node ? node->as_if<syntax::SimpleSequenceExprSyntax>() : nullptr;
        // [+] has no selector. The bound range already holds its limits, 1 and $.
        if (syntax && syntax->repetition)
            return TimingRange{syntax->repetition->sourceRange(), seq->repetition->range, true};
        return {};
    }
    return delayOf(expr, false);
}

Json upperBound(const SequenceRange &range, uint64_t extra = 0) {
    return range.max ? Json(extra + *range.max) : Json(nullptr);
}
} // namespace

AdviceList inspectSvaTiming(const BinaryAssertionExpr &imp, const std::string &clock, bool disabled,
                            const Report &report) {
    const bool next = imp.op == BinaryAssertionOperator::NonOverlappedImplication;
    if ((!next && imp.op != BinaryAssertionOperator::OverlappedImplication) ||
        !directSequence(imp.left) || !directSequence(imp.right))
        return {};
    AdviceList result;
    auto related = report.local("implication", "含意演算子");
    if (next && report.opts.enabled("KL-SVA-008")) {
        if (auto delay = delayOf(imp.right, true)) {
            auto &range = delay->bounds;
            const uint64_t offset = uint64_t(range.min) + 1;
            auto ticks = std::to_string(offset);
            if (!range.max)
                ticks += report.local(" or more", " 以上");
            else if (*range.max != range.min)
                ticks += "–" + std::to_string(uint64_t(*range.max) + 1);
            auto message =
                report.local(
                    "|=> adds one tick to the leading delay. The first consequent term is checked ",
                    "|=> で先頭の遅延に 1 拍が加わります。後件の先頭項は前件の終了から ") +
                ticks +
                report.local(" clock ticks after the antecedent ends. Check the intended latency.",
                             " 拍後に検査します。意図した遅延か確認してください。");
            result.push_back({"KL-SVA-008",
                              delay->site.start(),
                              std::move(message),
                              {{"clock", clock},
                               {"disableIff", disabled},
                               {"implication", "|=>"},
                               {"delayMin", range.min},
                               {"delayMax", upperBound(range)},
                               {"offsetMin", offset},
                               {"offsetMax", upperBound(range, 1)}},
                              {{imp.opRange.start(), related}},
                              delay->site.end()});
        }
    }
    if (report.opts.enabled("KL-SVA-009")) {
        auto info = antecedentRange(imp.left);
        if (info && (!info->bounds.max || info->bounds.min < *info->bounds.max)) {
            auto message = report.local(
                "The antecedent can match at multiple endpoints. Each match requires the "
                "consequent. Consider first_match only if the earliest match should count.",
                "前件は複数の時点で一致する可能性があり、一致ごとに後件が必要です。"
                "最初の一致だけを扱う意図なら first_match を検討してください。");
            result.push_back({"KL-SVA-009",
                              info->site.start(),
                              std::move(message),
                              {{"clock", clock},
                               {"disableIff", disabled},
                               {"implication", next ? "|=>" : "|->"},
                               {"kind", info->repetition ? "consecutive" : "delay"},
                               {"min", info->bounds.min},
                               {"max", upperBound(info->bounds)}},
                              {{imp.opRange.start(), related}},
                              info->site.end()});
        }
    }
    return result;
}
} // namespace kl
