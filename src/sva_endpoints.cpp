// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "sva_formal.h"
#include <algorithm>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Return the last sample's offset from the common start, not the sample count.
// Reject empty matches, named sequences and constructs with other clocks.
struct Endpoint {
    uint64_t offset;
    SourceLocation site;
};

std::optional<Endpoint> simpleEnd(const AssertionExpr &expr) {
    auto term = expr.as_if<SimpleAssertionExpr>();
    if (!term || !term->expr.type->isIntegral() ||
        term->expr.unwrapImplicitConversions().kind == ExpressionKind::AssertionInstance)
        return {};
    auto site = term->expr.sourceRange.start();
    if (!term->repetition)
        return Endpoint{0, site};
    auto &rep = *term->repetition;
    if (rep.kind != SequenceRepetition::Consecutive || !rep.range.min ||
        rep.range.max != rep.range.min)
        return {};
    return Endpoint{rep.range.min - 1, site};
}

std::optional<Endpoint> branchEnd(const AssertionExpr &expr) {
    auto concat = expr.as_if<SequenceConcatExpr>();
    if (!concat)
        return simpleEnd(expr);
    Endpoint end{};
    for (auto &part : concat->elements) {
        auto term = simpleEnd(*part.sequence);
        if (!term || part.delay.min != part.delay.max)
            return {};
        end.offset += part.delay.min + term->offset;
        end.site = term->site;
    }
    return end;
}

std::optional<Advice> previousAtEnd(const BinaryAssertionExpr &imp, const std::string &clock,
                                    bool disabled, const Report &report) {
    auto rhs = imp.right.as_if<SimpleAssertionExpr>();
    if (!rhs || rhs->repetition || imp.op != BinaryAssertionOperator::NonOverlappedImplication)
        return {};
    auto call = rhs->expr.unwrapImplicitConversions().as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->getSubroutineName() != "$past")
        return {};
    auto args = call->arguments();
    if (args.empty() || args.size() > 2 || !branchEnd(imp.left))
        return {};
    if (args.size() == 2) {
        auto depth = args[1]->unwrapImplicitConversions().as_if<IntegerLiteral>();
        if (!depth || depth->getValue().hasUnknown() || depth->getValue().as<uint32_t>() != 1)
            return {};
    }
    const auto &arg = args[0]->unwrapImplicitConversions();
    auto signal = arg.kind == ExpressionKind::NamedValue ? arg.getSymbolReference() : nullptr;
    if (!signal || !arg.type->isIntegral() ||
        (signal->kind != SymbolKind::Variable && signal->kind != SymbolKind::Net))
        return {};
    auto span = invocationRange(*call);
    return Advice{"KL-SVA-010",
                  span.start(),
                  report.local("|=> checks on the next tick, but $past reads the signal at the "
                               "antecedent's last tick. Check which sample you need.",
                               "|=> の後件は次のサンプルで判定しますが、$past が読むのは前件の"
                               "終端での値です。確認したい時点を見直してください。"),
                  {{"clock", clock},
                   {"disableIff", disabled},
                   {"implication", "|=>"},
                   {"sampledSignal", signal->name},
                   {"depth", 1},
                   {"checkOffset", 1},
                   {"sampledOffset", 0}},
                  {{imp.opRange.start(), report.local("nonoverlapped implication", "非重複含意")},
                   {signal->location, report.local("sampled signal", "参照する信号")}},
                  span.end()};
}

std::optional<Advice> differentEnds(const BinaryAssertionExpr &imp, const std::string &clock,
                                    bool disabled, const Report &report) {
    auto seq = imp.left.as_if<BinaryAssertionExpr>();
    if (!seq || seq->op != BinaryAssertionOperator::And || !simpleEnd(imp.right))
        return {};
    auto left = branchEnd(seq->left);
    auto right = branchEnd(seq->right);
    if (!left || !right || left->offset == right->offset)
        return {};
    bool next = imp.op == BinaryAssertionOperator::NonOverlappedImplication;
    auto start = std::max(left->offset, right->offset) + unsigned(next);
    auto message =
        report.local("Sequence and requires a common start. The branches end at offsets ",
                     "シーケンスの and は開始点をそろえます。左右の終端は開始から ") +
        std::to_string(left->offset) + report.local(" and ", " と ") +
        std::to_string(right->offset) +
        report.local(". If both match, the consequent starts at offset ",
                     " サンプル後です。両方が一致すると後件は開始から ") +
        std::to_string(start) + report.local(".", " サンプル後に始まります。");
    return Advice{"KL-SVA-011",
                  seq->opRange.start(),
                  std::move(message),
                  {{"clock", clock},
                   {"disableIff", disabled},
                   {"implication", next ? "|=>" : "|->"},
                   {"leftEnd", left->offset},
                   {"rightEnd", right->offset},
                   {"consequentStart", start}},
                  {{left->site, report.local("last left term", "左側の最終項")},
                   {right->site, report.local("last right term", "右側の最終項")},
                   {imp.opRange.start(), report.local("implication", "含意演算子")}},
                  seq->opRange.end()};
}
} // namespace

AdviceList inspectSvaEndpoints(const BinaryAssertionExpr &imp, const std::string &clock,
                               bool disabled, const Report &report) {
    AdviceList result;
    if (report.opts.enabled("KL-SVA-010")) {
        if (auto item = previousAtEnd(imp, clock, disabled, report))
            result.push_back(std::move(*item));
    }
    if (report.opts.enabled("KL-SVA-011")) {
        if (auto item = differentEnds(imp, clock, disabled, report))
            result.push_back(std::move(*item));
    }
    return result;
}
} // namespace kl
