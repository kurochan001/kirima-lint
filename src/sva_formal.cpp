// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "sva_formal.h"
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/types/Type.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
using Op = BinaryAssertionOperator;

bool implication(const BinaryAssertionExpr &expr) {
    return expr.op == Op::OverlappedImplication || expr.op == Op::NonOverlappedImplication;
}

bool simple(const AssertionExpr &expr) {
    auto atom = expr.as_if<SimpleAssertionExpr>();
    return atom && !atom->repetition && atom->expr.type->isIntegral() &&
           atom->expr.unwrapImplicitConversions().kind != ExpressionKind::AssertionInstance;
}

// The opt-in compatibility check concerns the fork pinned in kirimasim-formal-tests.
// Describe possible decision points, without assuming any particular input trace.
struct Decision {
    std::string_view shape;
    uint64_t early, last;
    SourceLocation site;
};

// If the same scalar already matched at this sample, requiring it again
// cannot produce an earlier failure. Only compare bound names, never spelling.
bool canFail(const Expression &value, const Expression *matched) {
    if (auto constant = value.getConstant(); constant && constant->isTrue())
        return false;
    if (!matched)
        return true;
    auto scalar = [](const Expression &expr) -> const Symbol * {
        const auto &v = expr.unwrapImplicitConversions();
        return v.kind == ExpressionKind::NamedValue && v.type->isIntegral() &&
                       v.type->getBitWidth() == 1
                   ? v.getSymbolReference()
                   : nullptr;
    };
    auto symbol = scalar(value);
    return !symbol || symbol != scalar(*matched);
}

// A required term may already fail before later required samples are due.
// A leading ##N by itself does not constitute an earlier required term.
std::optional<Decision> fixedChain(const AssertionExpr &expr, uint64_t start,
                                   const Expression *matched = nullptr) {
    auto chain = expr.as_if<SequenceConcatExpr>();
    if (!chain || chain->elements.size() < 2)
        return {};
    uint64_t last = start;
    for (auto &term : chain->elements) {
        if (!simple(*term.sequence) || term.delay.max != term.delay.min)
            return {};
        last += term.delay.min;
    }
    uint64_t early = start;
    for (auto &term : chain->elements) {
        early += term.delay.min;
        if (early == last)
            break;
        const auto &value = term.sequence->as<SimpleAssertionExpr>().expr;
        if (canFail(value, early == 0 ? matched : nullptr))
            return Decision{"requiredSequence", early, last, value.sourceRange.start()};
    }
    return {};
}

// A bounded two-item sequence can end at more than one sample. This remains
// true of first_match, even though only the earliest successful end is used.
std::optional<Decision> boundedEnds(const AssertionExpr &expr,
                                    const Expression *consequent = nullptr, bool next = false) {
    auto first = expr.as_if<FirstMatchAssertionExpr>();
    if (first && !first->matchItems.empty())
        return {};
    auto seq = (first ? first->seq : expr).as_if<SequenceConcatExpr>();
    if (!seq || seq->elements.size() != 2)
        return {};
    const auto &a = seq->elements[0], &b = seq->elements[1];
    if (!simple(*a.sequence) || !simple(*b.sequence) || a.delay.max != 0 || !b.delay.max ||
        b.delay.min >= *b.delay.max)
        return {};
    if (consequent &&
        !canFail(*consequent, next ? nullptr : &b.sequence->as<SimpleAssertionExpr>().expr))
        return {};
    return Decision{first ? "firstMatch" : "boundedRange", b.delay.min, *b.delay.max,
                    b.delayRange.start()};
}

std::optional<Decision> decision(const AssertionExpr &expr, bool cover) {
    if (cover) {
        // A cover hit may occur at the early end. A failed intermediate term
        // of a fixed-length cover sequence is not a hit.
        if (auto hit = boundedEnds(expr))
            return hit;
        auto chain = expr.as_if<SequenceConcatExpr>();
        if (!chain)
            return {};
        const auto &parts = chain->elements;
        if (parts.size() == 2 && parts[0].delay.max == 0 && parts[1].delay.max == 0 &&
            simple(*parts[1].sequence))
            return boundedEnds(*parts[0].sequence);
        if (parts.size() == 3 && parts[0].delay.max == 0 && parts[2].delay.max == 0 &&
            simple(*parts[0].sequence) && simple(*parts[1].sequence) &&
            simple(*parts[2].sequence)) {
            const auto &gap = parts[1];
            if (gap.delay.max && gap.delay.min < *gap.delay.max)
                return Decision{"boundedRange", gap.delay.min, *gap.delay.max,
                                gap.delayRange.start()};
        }
        return {};
    }
    if (auto imp = expr.as_if<BinaryAssertionExpr>(); imp && implication(*imp)) {
        const unsigned extra = imp->op == Op::NonOverlappedImplication;
        if (simple(imp->left))
            return fixedChain(imp->right, extra, &imp->left.as<SimpleAssertionExpr>().expr);
        if (simple(imp->right)) {
            if (auto ends = boundedEnds(imp->left, &imp->right.as<SimpleAssertionExpr>().expr,
                                        extra != 0)) {
                ends->early += extra;
                ends->last += extra;
                return ends;
            }
        }
        return {};
    }
    if (auto cond = expr.as_if<ConditionalAssertionExpr>();
        cond && cond->elseExpr && simple(cond->ifExpr)) {
        auto later = cond->elseExpr->as_if<UnaryAssertionExpr>();
        if (later && later->op == UnaryAssertionOperator::NextTime && !later->range &&
            simple(later->expr) &&
            canFail(cond->ifExpr.as<SimpleAssertionExpr>().expr, &cond->condition))
            return Decision{"ifNexttime", 0, 1, cond->condition.sourceRange.start()};
    }
    return fixedChain(expr, 0);
}

AdviceList inspectDisable(const DisableIffAssertionExpr &disable, const std::string &clock,
                          bool cover, const Report &report) {
    const auto *guard = &disable.condition.unwrapImplicitConversions();
    if (auto neg = guard->as_if<UnaryExpression>(); neg && neg->op == UnaryOperator::LogicalNot)
        guard = &neg->operand().unwrapImplicitConversions();
    auto symbol = guard->kind == ExpressionKind::NamedValue ? guard->getSymbolReference() : nullptr;
    if (!symbol || (symbol->kind != SymbolKind::Net && symbol->kind != SymbolKind::Variable) ||
        !guard->type->isIntegral() || guard->type->getBitWidth() != 1 || !disable.syntax)
        return {};
    auto window = decision(disable.expr, cover);
    if (!window)
        return {};
    auto range = disable.syntax->sourceRange();
    auto message = report.local(
        "On the formal fork using svlang 6c25f24, a later disable iff may hide an earlier ",
        "svlang 6c25f24 を使う formal フォークでは、後の disable iff で先に確定した");
    message += cover ? report.local("cover hit.", "カバー成立が見えなくなる場合があります。")
                     : report.local("assertion failure.", "違反が見えなくなる場合があります。");
    message += report.local(" Compare fixed-end checks or replay the trace.",
                            "終端を固定した検査や波形の再生で確認してください。");
    return {{"KL-SVA-012",
             range.start(),
             std::move(message),
             {{"clock", clock},
              {"kind", cover ? "cover" : "assert"},
              {"disableSignal", symbol->name},
              {"shape", window->shape},
              {"earlyOffset", window->early},
              {"lastOffset", window->last},
              {"svlang", "6c25f24"}},
             {{window->site, report.local("possible earlier decision", "早く確定し得る箇所")},
              {symbol->location, report.local("disable signal", "無効化信号の宣言")}},
             range.end()}};
}
} // namespace

AdviceList inspectSvaFormal(const ConcurrentAssertionStatement &stmt, const Report &report) {
    const bool cover = stmt.assertionKind == AssertionKind::CoverProperty;
    if (!cover && stmt.assertionKind != AssertionKind::Assert)
        return {};
    auto spec = stmt.propertySpec.as_if<ClockingAssertionExpr>();
    auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    const auto &value = event->expr.unwrapImplicitConversions();
    auto clk = value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
    if (!clk || !value.type->isIntegral() || value.type->getBitWidth() != 1)
        return {};
    const auto clock = std::string(event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ") +
                       std::string(clk->name);
    auto disable = spec->expr.as_if<DisableIffAssertionExpr>();
    const auto &expr = disable ? disable->expr : spec->expr;
    AdviceList results;
    auto append = [&](AdviceList items) {
        for (auto &item : items)
            results.push_back(std::move(item));
    };
    if (!cover) {
        if (auto imp = expr.as_if<BinaryAssertionExpr>(); imp && implication(*imp)) {
            if (report.opts.enabled("KL-SVA-008") || report.opts.enabled("KL-SVA-009"))
                append(inspectSvaTiming(*imp, clock, disable != nullptr, report));
            if (report.opts.enabled("KL-SVA-010") || report.opts.enabled("KL-SVA-011"))
                append(inspectSvaEndpoints(*imp, clock, disable != nullptr, report));
        }
    }
    if (disable && report.opts.enabled("KL-SVA-012"))
        append(inspectDisable(*disable, clock, cover, report));
    return results;
}
} // namespace kl
