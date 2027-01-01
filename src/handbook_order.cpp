// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "handbook.h"
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

const Expression &withoutCasts(const Expression &expr) {
    auto value = &expr.unwrapImplicitConversions();
    while (auto cast = value->as_if<ConversionExpression>())
        value = &cast->operand().unwrapImplicitConversions();
    return *value;
}

const ValueSymbol *wholeSignal(const Expression &expr) {
    auto &value = withoutCasts(expr);
    auto symbol = value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
    if (!symbol || (symbol->kind != SymbolKind::Variable && symbol->kind != SymbolKind::Net))
        return nullptr;
    return &symbol->as<ValueSymbol>();
}

bool inModule(const Symbol &symbol) {
    auto scope = symbol.getParentScope();
    return scope && (scope->asSymbol().kind == SymbolKind::InstanceBody ||
                     scope->asSymbol().kind == SymbolKind::GenerateBlock);
}

namespace {
std::optional<int64_t> integer(const Expression &expr, const Symbol &scope) {
    EvalContext ctx(scope);
    auto value = expr.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer().as<int64_t>();
}

// The index variable and the last value of a loop that counts up by one.
struct CountingLoop {
    const ValueSymbol *index;
    int64_t last;
    const ForLoopStatement *loop;
};

std::optional<CountingLoop> countingLoop(const ForLoopStatement &loop) {
    auto stop = loop.stopExpr ? loop.stopExpr->as_if<BinaryExpression>() : nullptr;
    if (!stop ||
        (stop->op != BinaryOperator::LessThan && stop->op != BinaryOperator::LessThanEqual) ||
        loop.steps.size() != 1)
        return {};
    auto index = wholeSignal(stop->left());
    auto limit = index ? integer(stop->right(), *index) : std::nullopt;
    if (!limit)
        return {};
    bool byOne = false;
    if (auto step = loop.steps[0]->as_if<UnaryExpression>())
        byOne = wholeSignal(step->operand()) == index && (step->op == UnaryOperator::Preincrement ||
                                                          step->op == UnaryOperator::Postincrement);
    else if (auto assign = loop.steps[0]->as_if<AssignmentExpression>();
             assign && wholeSignal(assign->left()) == index) {
        auto sum = withoutCasts(assign->right()).as_if<BinaryExpression>();
        byOne = sum && sum->op == BinaryOperator::Add && integer(sum->right(), *index) == 1 &&
                (assign->isCompound() || wholeSignal(sum->left()) == index);
    }
    if (!byOne)
        return {};
    return CountingLoop{index, stop->op == BinaryOperator::LessThan ? *limit - 1 : *limit, &loop};
}

const Symbol *arrayOf(const Expression &expr) {
    auto select = withoutCasts(expr).as_if<ElementSelectExpression>();
    return select ? wholeSignal(select->value()) : nullptr;
}

// An order number comes from one counter that only its reset clears. Entries
// rebuilt from the occupied slots, or a counter cleared when idle, stay silent.
struct Tickets : ModuleVisitor<Tickets> {
    using ModuleVisitor::handle;
    struct Counter {
        const BinaryExpression *step = nullptr;
        const Symbol *signal = nullptr;
        int constants = 0;
        bool other = false;
    };
    struct Entries {
        const Symbol *source = nullptr;
        SourceRange store;
        bool other = false;
    };
    std::map<const Symbol *, Counter> counters;
    std::map<const Symbol *, Entries> arrays;
    std::vector<std::pair<const Symbol *, const BinaryExpression *>> comparisons;

    void handle(const AssignmentExpression &expr) {
        visitDefault(expr);
        auto &value = withoutCasts(expr.right());
        if (auto array = arrayOf(expr.left())) {
            auto &entry = arrays[array];
            auto source = wholeSignal(value);
            if (source && !expr.isCompound() && (!entry.source || entry.source == source)) {
                entry.source = source;
                entry.store = expr.left().sourceRange;
            } else if (expr.isCompound() || !integer(value, *array))
                entry.other = true;
            return;
        }
        auto target = wholeSignal(expr.left());
        if (!target || !target->getType().isIntegral())
            return;
        auto &counter = counters[target];
        counter.signal = target;
        auto sum = value.as_if<BinaryExpression>();
        if (sum && sum->op == BinaryOperator::Add &&
            (expr.isCompound() || wholeSignal(sum->left()) == target) &&
            integer(sum->right(), *target).value_or(0) > 0)
            counter.step = sum;
        else if (!expr.isCompound() && integer(value, *target))
            ++counter.constants;
        else
            counter.other = true;
    }

    void handle(const BinaryExpression &expr) {
        visitDefault(expr);
        if (!OpInfo::isRelational(expr.op))
            return;
        auto left = arrayOf(expr.left());
        if (left && left == arrayOf(expr.right()))
            comparisons.emplace_back(left, &expr);
    }
};

// Record the entries an array exposes to loops and the indices that select
// them for writing. Any other use leaves the coverage of the loop open.
struct LoopRanges : ModuleVisitor<LoopRanges> {
    using ModuleVisitor::handle;
    struct Use {
        const CountingLoop *partial = nullptr;
        bool complete = false;
        std::vector<const Expression *> writes;
    };
    std::map<const ValueSymbol *, Use> uses;
    std::vector<CountingLoop> active;
    std::vector<std::unique_ptr<CountingLoop>> partials;
    std::set<const Symbol *> compared;
    const ValueSymbol *target = nullptr;

    static std::optional<ConstantRange> range(const ValueSymbol &array) {
        auto &type = array.getType();
        if (!type.hasFixedRange() || type.isScalar())
            return {};
        auto bounds = type.getFixedRange();
        return bounds.lower() == 0 ? std::optional(bounds) : std::nullopt;
    }

    void handle(const ForLoopStatement &stmt) {
        auto loop = countingLoop(stmt);
        if (loop)
            active.push_back(*loop);
        stmt.body.visit(*this);
        if (loop)
            active.pop_back();
    }

    void write(const Expression &expr) {
        if (auto select = expr.as_if<ElementSelectExpression>()) {
            if (auto array = wholeSignal(select->value()))
                uses[array].writes.push_back(&select->selector());
            else
                write(select->value());
            select->selector().visit(*this);
        } else if (auto member = expr.as_if<MemberAccessExpression>())
            write(member->value());
        else if (auto part = expr.as_if<RangeSelectExpression>()) {
            write(part->value());
            part->left().visit(*this);
            part->right().visit(*this);
        } else if (auto join = expr.as_if<ConcatenationExpression>()) {
            for (auto item : join->operands())
                write(*item);
        }
    }

    void handle(const AssignmentExpression &expr) {
        write(expr.left());
        auto select = expr.left().as_if<ElementSelectExpression>();
        auto saved = std::exchange(target, select ? wholeSignal(select->value()) : nullptr);
        expr.right().visit(*this);
        target = saved;
    }

    void handle(const ElementSelectExpression &expr) {
        expr.selector().visit(*this);
        auto array = wholeSignal(expr.value());
        if (!array) {
            expr.value().visit(*this);
            return;
        }
        auto bounds = range(*array);
        if (!bounds)
            return;
        auto &use = uses[array];
        auto index = wholeSignal(expr.selector());
        for (auto &loop : active) {
            if (index != loop.index)
                continue;
            // Moving entries within one array is not an evaluation of all entries.
            if (loop.last >= bounds->upper() || target == array)
                use.complete = true;
            else if (!use.partial || use.partial->last < loop.last) {
                partials.push_back(std::make_unique<CountingLoop>(loop));
                use.partial = partials.back().get();
            }
            return;
        }
        // A named index follows the same range as the writes. Constants and
        // computed indices may cover the remaining entries.
        if (!index)
            use.complete = true;
    }

    void handle(const NamedValueExpression &expr) {
        if (auto array = wholeSignal(expr); array && range(*array))
            uses[array].complete = true;
    }

    void compare(const Expression &expr) {
        if (auto symbol = wholeSignal(expr))
            compared.insert(symbol);
    }
    void handle(const BinaryExpression &expr) {
        if (OpInfo::isComparison(expr.op)) {
            compare(expr.left());
            compare(expr.right());
        }
        visitDefault(expr);
    }
    void handle(const InsideExpression &expr) {
        compare(expr.left());
        visitDefault(expr);
    }
    void handle(const CaseStatement &stmt) {
        compare(stmt.expr);
        visitDefault(stmt);
    }
};
} // namespace

// IEEE 1800-2023 11.6.1 and 11.8.1. The stored sum keeps the width of the
// counter, so a relational operator sees the order reversed after the wrap.
AdviceList inspectTicketOrder(const InstanceBodySymbol &body, const Report &report) {
    Tickets scan;
    body.visit(scan);
    AdviceList result;
    std::set<const Symbol *> reported;
    for (auto [array, compare] : scan.comparisons) {
        auto entry = scan.arrays.find(array);
        if (entry == scan.arrays.end() || !entry->second.source || entry->second.other)
            continue;
        auto pos = scan.counters.find(entry->second.source);
        if (pos == scan.counters.end() || !pos->second.step || pos->second.other ||
            pos->second.constants > 1)
            continue;
        auto width = pos->first->as<ValueSymbol>().getType().getBitWidth();
        // A 64-bit count does not wrap within any practical run.
        if (width >= 64 || !reported.insert(array).second)
            continue;
        auto range = compare->sourceRange;
        result.push_back(
            {"KL-RTL-058",
             range.start(),
             report.local("These entries are ordered by a running count. After the count wraps, "
                          "a new entry compares as older than the existing ones. Keep a rank "
                          "among the occupied entries or compare the sign of the difference.",
                          "通し番号の大小で順序を決めています。番号が一巡すると、新しい項目が既存の"
                          "項目より古いと判定されます。使用中の項目内の順位で管理するか、"
                          "差の符号で比較してください。"),
             {{"array", array->name},
              {"counter", pos->first->name},
              {"width", width},
              {"operator", OpInfo::getText(compare->op)}},
             {{pos->second.step->sourceRange.start(),
               report.local("count that wraps", "一巡する加算")},
              {entry->second.store.start(), report.local("stored order", "順序の保存")}},
             range.end()});
    }
    return result;
}

// IEEE 1800-2023 7.4. The index is valid for the array, so neither the
// write nor the read reports anything. Only the loop misses the entry.
AdviceList inspectPartialLoop(const InstanceBodySymbol &body, const Report &report) {
    LoopRanges scan;
    body.visit(scan);
    AdviceList result;
    for (auto &[array, use] : scan.uses) {
        if (!use.partial || use.complete || !inModule(*array))
            continue;
        const int64_t size = LoopRanges::range(*array)->width();
        for (auto selector : use.writes) {
            auto index = wholeSignal(*selector);
            if (!index || index->getType().isSigned() || !index->getType().isIntegral() ||
                scan.compared.contains(index))
                continue;
            auto bits = index->getType().getBitWidth();
            const int64_t highest =
                bits < 32 ? std::min((int64_t(1) << bits) - 1, size - 1) : size - 1;
            if (highest <= use.partial->last)
                continue;
            auto range = use.partial->loop->stopExpr->sourceRange;
            result.push_back(
                {"KL-RTL-059",
                 range.start(),
                 report.local("This loop leaves out entries that a write can select. Reject an "
                              "index outside the loop range or include every entry.",
                              "このループが調べない要素にも書き込みできます。ループの範囲外の添字を"
                              "受け付けないか、すべての要素を調べてください。"),
                 {{"array", array->name},
                  {"entries", size},
                  {"lastInLoop", use.partial->last},
                  {"index", index->name},
                  {"highestIndex", highest}},
                 {{selector->sourceRange.start(), report.local("write index", "書き込みの添字")},
                  {array->location, report.local("array declaration", "配列の宣言")}},
                 range.end()});
            break;
        }
    }
    return result;
}
} // namespace kl
