// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ddr.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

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

const Symbol *scalar(const Expression &expr) {
    auto s = signal(expr);
    return s && expr.type->getBitWidth() == 1 ? s : nullptr;
}

const Expression *condition(const ConditionalStatement &stmt) {
    if (stmt.conditions.size() != 1 || stmt.conditions[0].pattern)
        return nullptr;
    return &stmt.conditions[0].expr->unwrapImplicitConversions();
}

const AssignmentExpression *write(const Statement &s) {
    auto line = sequenceBody(s).as_if<ExpressionStatement>();
    auto expr = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
    if (!expr || !expr->isNonBlocking() || expr->timingControl || expr->isCompound() ||
        !signal(expr->left()))
        return nullptr;
    return expr;
}

bool constant(const Expression &expr, const Symbol &context, bool expected) {
    EvalContext ctx(context);
    auto value = expr.eval(ctx);
    return value.isInteger() && !value.hasUnknown() && value.isTrue() == expected;
}

// Look for a write-one-to-clear shape: one selected data bit and one or
// more independent positive enables. A reset or a simple clear is insufficient.
struct Clear {
    const Symbol *data = nullptr;
    int32_t index = 0;
    std::set<const Symbol *> gates;

    const UnaryExpression *reduction = nullptr;
    int32_t last = 0;

    bool collect(const Expression &expr, bool allowRange = false) {
        const auto &e = expr.unwrapImplicitConversions();
        if (auto op = e.as_if<BinaryExpression>(); op && op->op == BinaryOperator::LogicalAnd)
            return collect(op->left(), allowRange) && collect(op->right(), allowRange);
        if (auto s = scalar(e))
            return gates.insert(s).second;
        if (allowRange && !data) {
            auto op = e.as_if<UnaryExpression>();
            if (op && op->op == UnaryOperator::BitwiseOr) {
                auto range =
                    op->operand().unwrapImplicitConversions().as_if<RangeSelectExpression>();
                if (!range || range->getSelectionKind() != RangeSelectionKind::Simple ||
                    !(data = signal(range->value())) || !range->type->isSimpleBitVector())
                    return false;
                EvalContext ctx(*data);
                auto a = range->left().eval(ctx);
                auto b = range->right().eval(ctx);
                if (!a.isInteger() || !b.isInteger() || a.hasUnknown() || b.hasUnknown())
                    return false;
                auto first = a.integer().as<int32_t>();
                auto end = b.integer().as<int32_t>();
                auto bounds = range->value().type->getFixedRange();
                if (!first || !end || *first == *end || !bounds.containsPoint(*first) ||
                    !bounds.containsPoint(*end))
                    return false;
                index = *first;
                last = *end;
                reduction = op;
                return true;
            }
        }
        auto bit = e.as_if<ElementSelectExpression>();
        if (!bit || data || !(data = signal(bit->value())) || bit->value().type->getBitWidth() < 2)
            return false;
        EvalContext ctx(*data);
        auto value = bit->selector().eval(ctx);
        if (!value.isInteger() || value.hasUnknown())
            return false;
        auto i = value.integer().as<int32_t>();
        if (!i || !bit->value().type->getFixedRange().containsPoint(*i))
            return false;
        index = *i;
        return true;
    }
};

void checkPriority(AdviceList &result, const Statement &statement, const Report &report) {
    auto clear = sequenceBody(statement).as_if<ConditionalStatement>();
    if (!clear || !clear->ifFalse)
        return;
    auto set = sequenceBody(*clear->ifFalse).as_if<ConditionalStatement>();
    if (!set || set->ifFalse)
        return;
    auto onClear = condition(*clear);
    auto onSet = condition(*set);
    auto event = onSet ? scalar(*onSet) : nullptr;
    Clear terms;
    if (!event || !onClear || !terms.collect(*onClear) || !terms.data || terms.gates.empty() ||
        terms.gates.contains(event))
        return;
    auto low = write(clear->ifTrue);
    auto high = write(set->ifTrue);
    auto flag = low ? scalar(low->left()) : nullptr;
    if (!flag || flag == event || terms.gates.contains(flag) || !high ||
        scalar(high->left()) != flag || !constant(low->right(), *flag, false) ||
        !constant(high->right(), *flag, true))
        return;
    auto site = onClear->sourceRange;
    result.push_back(
        {"KL-RTL-041",
         site.start(),
         report.local("This clear takes priority over the set event. Check which value the flag "
                      "should retain when both occur on the same edge.",
                      "この分岐ではクリアがセットより優先されます。同じエッジで両方が成立したときに"
                      "フラグに残す値を確認してください。"),
         {{"flag", flag->name},
          {"priority", "clear"},
          {"dataSignal", terms.data->name},
          {"bitIndex", terms.index},
          {"setSignal", event->name}},
         {{onSet->sourceRange.start(), report.local("lower-priority set", "優先度の低いセット")},
          {flag->location, report.local("flag declaration", "フラグの宣言")}},
         site.end()});
}

// A multi-bit clear is suspicious only where neighbouring flags are
// individually cleared by bits of the same bus under the same enables.
void checkClearGroup(AdviceList &result, const StatementList &list, const Report &report) {
    struct Entry {
        const Symbol *flag;
        Clear terms;
        SourceLocation location;
    };
    std::vector<Entry> entries;
    for (auto stmt : list.list) {
        auto set = sequenceBody(*stmt).as_if<ConditionalStatement>();
        if (!set || !set->ifFalse)
            continue;
        auto clear = sequenceBody(*set->ifFalse).as_if<ConditionalStatement>();
        if (!clear || clear->ifFalse)
            continue;
        auto high = write(set->ifTrue), low = write(clear->ifTrue);
        auto flag = high ? scalar(high->left()) : nullptr;
        auto onSet = condition(*set), onClear = condition(*clear);
        auto event = onSet ? scalar(*onSet) : nullptr;
        if (!flag || !event || flag == event || !onClear || !low || scalar(low->left()) != flag ||
            !constant(high->right(), *flag, true) || !constant(low->right(), *flag, false))
            continue;
        Clear terms;
        if (!terms.collect(*onClear, true) || !terms.data || terms.gates.empty() ||
            terms.gates.contains(event) || terms.gates.contains(flag))
            continue;
        entries.push_back({flag, std::move(terms), onClear->sourceRange.start()});
    }
    for (auto &entry : entries) {
        auto &terms = entry.terms;
        if (!terms.reduction)
            continue;
        ConstantRange range(terms.index, terms.last);
        std::set<int32_t> bits;
        std::set<const Symbol *> peers;
        SourceLocation peer;
        for (auto &other : entries) {
            auto &single = other.terms;
            if (single.reduction || other.flag == entry.flag || terms.data != single.data ||
                terms.gates != single.gates || !range.containsPoint(single.index))
                continue;
            if (bits.contains(single.index) || peers.contains(other.flag))
                continue;
            bits.insert(single.index);
            peers.insert(other.flag);
            if (!peer)
                peer = other.location;
        }
        if (peers.size() < 2)
            continue;
        auto site = terms.reduction->sourceRange;
        result.push_back(
            {"KL-RTL-050",
             site.start(),
             report.local("This flag can be cleared by writes to several peer bits. Check whether "
                          "the write-one-to-clear condition should select a single bit.",
                          "ほかのフラグのビットに 1 を書いても、クリア条件が成立します。"
                          "書き込みクリアの対象を 1 ビットに限定するか確認してください。"),
             {{"flag", entry.flag->name},
              {"dataSignal", terms.data->name},
              {"left", terms.index},
              {"right", terms.last},
              {"overlappingFlags", peers.size()}},
             {{peer, report.local("individual clear", "個別のクリア条件")},
              {entry.flag->location, report.local("flag declaration", "フラグの宣言")}},
             site.end()});
    }
}

struct ReadsSignal : ASTVisitor<ReadsSignal, VisitFlags::Expressions> {
    bool found = false;
    void handle(const ValueExpressionBase &expr) {
        if (signal(expr))
            found = true;
    }
};

// Compare only homogeneous counter banks. Both arms must write the same
// registers exactly once, and every ordinary update must be a self-addition.
void checkCounters(AdviceList &result, const ConditionalStatement &branch, const Expression &guard,
                   const Report &report) {
    auto op = guard.as_if<BinaryExpression>();
    if (!op || op->op != BinaryOperator::LogicalOr || !branch.ifFalse)
        return;
    auto control = [](const Expression &e) {
        const auto &value = e.unwrapImplicitConversions();
        auto neg = value.as_if<UnaryExpression>();
        return neg && neg->op == UnaryOperator::LogicalNot
                   ? scalar(neg->operand().unwrapImplicitConversions())
                   : scalar(value);
    };
    auto left = control(op->left()), right = control(op->right());
    if (!left || !right || left == right)
        return;
    auto clears = sequenceBody(branch.ifTrue).as_if<StatementList>();
    auto updates = sequenceBody(*branch.ifFalse).as_if<StatementList>();
    if (!clears || !updates || clears->list.size() < 3 ||
        clears->list.size() != updates->list.size())
        return;
    std::map<const Symbol *, const AssignmentExpression *> increments;
    unsigned width = 0;
    for (auto stmt : updates->list) {
        // A counter may be enabled by an event rather than adding zero.
        auto enabled = sequenceBody(*stmt).as_if<ConditionalStatement>();
        if (enabled && (enabled->ifFalse || !condition(*enabled)))
            return;
        auto update = write(enabled ? enabled->ifTrue : *stmt);
        if (!update)
            return;
        auto var = signal(update->left());
        auto bits = update->left().type->getBitWidth();
        auto add = update->right().unwrapImplicitConversions().as_if<BinaryExpression>();
        if (bits < 2 || (width && bits != width) || !add || add->op != BinaryOperator::Add ||
            signal(add->left().unwrapImplicitConversions()) != var ||
            !increments.emplace(var, update).second)
            return;
        width = bits;
    }

    const AssignmentExpression *exception = nullptr;
    const AssignmentExpression *increment = nullptr;
    for (auto stmt : clears->list) {
        auto reset = write(*stmt);
        if (!reset)
            return;
        auto var = signal(reset->left());
        auto entry = increments.extract(var);
        if (!entry)
            return;
        if (constant(reset->right(), *var, false))
            continue;
        ReadsSignal reads;
        reset->right().visit(reads);
        if (exception || !reads.found)
            return;
        exception = reset;
        increment = entry.mapped();
    }
    if (!exception)
        return;
    auto site = exception->right().sourceRange;
    result.push_back(
        {"KL-RTL-042",
         site.start(),
         report.local(
             "This counter reads a signal while its peers are cleared to zero. Check "
             "reset and clear separately, including a simultaneous count event.",
             "ほかのカウンターを 0 にクリアする分岐で、このカウンターだけが信号を参照します。"
             "リセット時とクリア時の値を、計数イベントが重なる場合も含めて確認してください。"),
         {{"counter", signal(exception->left())->name},
          {"width", width},
          {"zeroedPeers", clears->list.size() - 1}},
         {{guard.sourceRange.start(), report.local("shared control", "共通の制御条件")},
          {increment->left().sourceRange.start(),
           report.local("counter update", "カウンターの更新")}},
         site.end()});
}
} // namespace

AdviceList inspectDdrReset(const ProceduralBlockSymbol &block, const Report &report) {
    if (block.procedureKind != ProceduralBlockKind::AlwaysFF)
        return {};
    auto timed = sequenceBody(block.getBody()).as_if<TimedStatement>();
    auto event = timed ? timed->timing.as_if<SignalEventControl>() : nullptr;
    if (!event || event->iffCondition || !scalar(event->expr.unwrapImplicitConversions()) ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    const auto &body = sequenceBody(timed->stmt);
    auto branch = body.as_if<ConditionalStatement>();
    auto guard = branch ? condition(*branch) : nullptr;
    AdviceList result;
    if (guard && report.opts.enabled("KL-RTL-042"))
        checkCounters(result, *branch, *guard, report);
    const bool priority = report.opts.enabled("KL-RTL-041");
    if (priority || report.opts.enabled("KL-RTL-050")) {
        // Look at direct updates or the normal arm after a synchronous reset.
        const Statement *updates = &body;
        if (guard && branch->ifFalse) {
            auto neg = guard->as_if<UnaryExpression>();
            if (scalar(*guard) || (neg && neg->op == UnaryOperator::LogicalNot &&
                                   scalar(neg->operand().unwrapImplicitConversions())))
                updates = &sequenceBody(*branch->ifFalse);
        }
        if (auto list = updates->as_if<StatementList>()) {
            if (report.opts.enabled("KL-RTL-050"))
                checkClearGroup(result, *list, report);
            if (priority) {
                for (auto stmt : list->list)
                    checkPriority(result, *stmt, report);
            }
        } else if (priority)
            checkPriority(result, *updates, report);
    }
    return result;
}
} // namespace kl
