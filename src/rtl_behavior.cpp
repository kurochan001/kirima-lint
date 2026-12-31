// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *signal(const Expression &expr) {
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isSimpleBitVector())
        return nullptr;
    auto s = expr.getSymbolReference();
    return s && (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net) ? s : nullptr;
}

// Restrict the sensitivity check to pure expressions. Do not assume a call,
// an indirect read or a nested assignment has a complete set of visible reads.
bool collectReads(const Expression &expr, std::vector<const Expression *> &reads) {
    auto &v = expr.unwrapImplicitConversions();
    if (signal(v)) {
        reads.push_back(&v);
        return true;
    }
    if (auto binary = v.as_if<BinaryExpression>())
        return collectReads(binary->left(), reads) && collectReads(binary->right(), reads);
    if (auto unary = v.as_if<UnaryExpression>())
        return !OpInfo::isLValue(unary->op) && collectReads(unary->operand(), reads);
    if (auto mux = v.as_if<ConditionalExpression>())
        return mux->conditions.size() == 1 && !mux->conditions[0].pattern &&
               collectReads(*mux->conditions[0].expr, reads) && collectReads(mux->left(), reads) &&
               collectReads(mux->right(), reads);
    return v.kind == ExpressionKind::IntegerLiteral ||
           v.kind == ExpressionKind::UnbasedUnsizedIntegerLiteral;
}

const Symbol *simpleWrite(const Statement &stmt, std::vector<const Expression *> &reads) {
    auto s = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto a = s ? s->expr.as_if<AssignmentExpression>() : nullptr;
    if (!a || !a->isBlocking() || a->isCompound() || a->timingControl || a->isLValueArg() ||
        !collectReads(a->right(), reads))
        return nullptr;
    return signal(a->left());
}

bool unknownLiteral(const Expression &expr) {
    if (auto fill = expr.as_if<UnbasedUnsizedIntegerLiteral>())
        return fill->getLiteralValue().isUnknown();
    if (auto number = expr.as_if<IntegerLiteral>())
        return number->getValue().hasUnknown();
    return false;
}
} // namespace

AdviceList inspectSensitivity(const ProceduralBlockSymbol &block, const Report &report) {
    if (block.procedureKind != ProceduralBlockKind::Always || block.isFromAssertion)
        return {};
    auto timed = sequenceBody(block.getBody()).as_if<TimedStatement>();
    if (!timed)
        return {};
    std::set<const Symbol *> events;
    auto add = [&](const TimingControl &timing) {
        auto event = timing.as_if<SignalEventControl>();
        if (!event || event->edge != EdgeKind::None || event->iffCondition)
            return false;
        auto s = signal(event->expr.unwrapImplicitConversions());
        if (!s)
            return false;
        events.insert(s);
        return true;
    };
    if (auto list = timed->timing.as_if<EventListControl>()) {
        for (auto event : list->events)
            if (!add(*event))
                return {};
    } else if (!add(timed->timing))
        return {};

    std::vector<const Expression *> reads;
    const Symbol *target = nullptr;
    auto &body = sequenceBody(timed->stmt);
    if (auto branch = body.as_if<ConditionalStatement>()) {
        if (!branch->ifFalse || branch->conditions.size() != 1 || branch->conditions[0].pattern ||
            !collectReads(*branch->conditions[0].expr, reads))
            return {};
        target = simpleWrite(branch->ifTrue, reads);
        if (target != simpleWrite(*branch->ifFalse, reads))
            return {};
    } else
        target = simpleWrite(body, reads);
    if (!target)
        return {};
    bool overlaps = false;
    AdviceList result;
    std::set<const Symbol *> seen;
    for (auto read : reads) {
        auto s = signal(*read);
        if (s == target)
            return {};
        if (events.contains(s)) {
            overlaps = true;
            continue;
        }
        if (!seen.insert(s).second)
            continue;
        result.push_back(
            {"KL-RTL-027",
             read->sourceRange.start(),
             report.local(
                 "The explicit sensitivity list omits a signal read here. "
                 "Changing it alone cannot wake this block. Check whether always_comb is intended.",
                 "参照する信号が感度リストから抜けています。この信号だけが変化しても"
                 "再評価されません。組み合わせ回路なら always_comb を検討してください。"),
             {{"missing", s->name}, {"target", target->name}},
             {{timed->timing.sourceRange.start(), report.local("sensitivity list", "感度リスト")},
              {s->location, report.local("omitted signal", "リストにない信号の宣言")}},
             read->sourceRange.end()});
    }
    if (!overlaps)
        return {}; // A separate trigger can deliberately sample unrelated data.
    return result;
}

std::optional<Advice> inspectGuard(const Expression &expr, const Report &report) {
    auto &condition = expr.unwrapImplicitConversions();
    if (auto unary = condition.as_if<UnaryExpression>();
        unary && report.opts.enabled("KL-RTL-028") && unary->op == UnaryOperator::BitwiseNot) {
        auto &input = unary->operand().unwrapImplicitConversions();
        auto s = signal(input);
        if (!s || input.type->getBitWidth() < 2)
            return {};
        return Advice{
            "KL-RTL-028",
            unary->opRange.start(),
            report.local(
                "Bitwise ~ on this vector makes the condition true when any bit is 0. "
                "For an all-zero test with known bits, use logical !.",
                "複数ビットを ~ で反転すると、0 のビットが一つでもあれば条件が真になります。"
                "全ビットが既知で全て 0 かを調べる意図なら ! を検討してください。"),
            {{"signal", s->name}, {"width", input.type->getBitWidth()}},
            {{s->location, report.local("vector declaration", "ベクタの宣言")}},
            unary->opRange.end()};
    }
    auto cmp = condition.as_if<BinaryExpression>();
    if (!report.opts.enabled("KL-RTL-029") || !cmp ||
        (cmp->op != BinaryOperator::Equality && cmp->op != BinaryOperator::Inequality))
        return {};
    auto value = &cmp->left().unwrapImplicitConversions();
    auto literal = &cmp->right().unwrapImplicitConversions();
    if (!unknownLiteral(*literal))
        std::swap(value, literal);
    auto s = signal(*value);
    if (!s || !unknownLiteral(*literal))
        return {};
    return Advice{
        "KL-RTL-029",
        cmp->opRange.start(),
        report.local(
            "Logical comparison with an X/Z literal can yield X, which skips the true "
            "branch. Check whether an exact four-state match or an unknown-bit test is intended.",
            "X/Z を含む定数との論理比較は X になる場合があり、真の分岐に入りません。"
            "4 値の完全一致と未知ビットの検出のどちらが目的か確認してください。"),
        {{"signal", s->name}, {"operator", OpInfo::getText(cmp->op)}},
        {{literal->sourceRange.start(), report.local("X/Z literal", "X/Z を含む定数")},
         {s->location, report.local("compared signal", "比較する信号の宣言")}},
        cmp->opRange.end()};
}

AdviceList inspectIndex(const ElementSelectExpression &expr, const Report &report) {
    auto &base = expr.value();
    auto &index = expr.selector().unwrapImplicitConversions();
    auto vector = signal(base), selector = signal(index);
    if (!vector || !selector || !base.type->isPackedArray() || !expr.type->isScalar() ||
        index.type->isSigned())
        return {};
    auto range = base.type->getFixedRange();
    auto bits = index.type->getBitWidth();
    if (range.lower() != 0 || bits >= 32 || (uint64_t{1} << bits) >= base.type->getBitWidth())
        return {};
    auto maxIndex = (uint64_t{1} << bits) - 1;
    auto message =
        report.local("The highest index this selector can represent is ",
                     "この添字で表せる最大値は ") +
        std::to_string(maxIndex) +
        report.local(". Check whether higher indices are intentionally unused.",
                     " です。それより大きい番号のビットを選択しない意図か確認してください。");
    return {{"KL-RTL-030",
             index.sourceRange.start(),
             std::move(message),
             {{"vector", vector->name},
              {"width", base.type->getBitWidth()},
              {"index", selector->name},
              {"indexWidth", bits},
              {"maxIndex", maxIndex}},
             {{vector->location, report.local("vector declaration", "ベクタの宣言")},
              {selector->location, report.local("index declaration", "添字の宣言")}},
             index.sourceRange.end()}};
}
} // namespace kl
