// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "issues.h"
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/ClassSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// The variable or property at the root of selects, as a in a[i][j + 1].
const Symbol *rootOf(const Expression &expr) {
    auto &plain = expr.unwrapImplicitConversions();
    if (auto select = plain.as_if<ElementSelectExpression>())
        return rootOf(select->value());
    if (auto member = plain.as_if<MemberAccessExpression>())
        return &member->member;
    return plain.kind == ExpressionKind::NamedValue ? plain.getSymbolReference() : nullptr;
}

bool isConstant(const Expression &expr) {
    auto &plain = expr.unwrapImplicitConversions();
    if (plain.kind == ExpressionKind::IntegerLiteral)
        return true;
    auto symbol = plain.getSymbolReference();
    return symbol && symbol->kind == SymbolKind::Parameter;
}

// IEEE 1800-2023 18.5.7.1 and 18.5.12. An index outside the array is not
// removed by itself. A predicate on the loop variable has to exclude it.
struct Neighbors : ASTVisitor<Neighbors, VisitFlags::AllGood> {
    const Symbol *array;
    std::set<const Symbol *> loopVars;
    const ElementSelectExpression *found = nullptr;
    const Symbol *index = nullptr;
    bool guarded = false;

    // A loop variable outside of an index, as in i > 0, is a guard.
    struct Predicate : ASTVisitor<Predicate, VisitFlags::Expressions> {
        const std::set<const Symbol *> &loopVars;
        bool found = false;
        explicit Predicate(const std::set<const Symbol *> &loopVars) : loopVars(loopVars) {}
        void handle(const ElementSelectExpression &expr) { expr.value().visit(*this); }
        void handle(const NamedValueExpression &expr) { found |= loopVars.contains(&expr.symbol); }
    };
    bool guards(const Expression &expr) const {
        Predicate predicate(loopVars);
        expr.visit(predicate);
        return predicate.found;
    }
    template <typename T> void visitWith(const Expression &condition, const T &item) {
        auto outer = guarded;
        guarded |= guards(condition);
        item.visit(*this);
        guarded = outer;
    }

    const Symbol *neighbor(const Expression &selector) const {
        auto sum = selector.unwrapImplicitConversions().as_if<BinaryExpression>();
        if (!sum || (sum->op != BinaryOperator::Add && sum->op != BinaryOperator::Subtract))
            return nullptr;
        auto loop = [&](const Expression &expr) {
            auto symbol = expr.unwrapImplicitConversions().getSymbolReference();
            return symbol && loopVars.contains(symbol) ? symbol : nullptr;
        };
        if (isConstant(sum->right()))
            return loop(sum->left());
        return sum->op == BinaryOperator::Add && isConstant(sum->left()) ? loop(sum->right())
                                                                         : nullptr;
    }

    void handle(const ElementSelectExpression &expr) {
        auto &type = expr.value().type->getCanonicalType();
        if (!found && !guarded && type.isUnpackedArray() && !type.isAssociativeArray() &&
            rootOf(expr.value()) == array) {
            index = neighbor(expr.selector());
            if (index)
                found = &expr;
        }
        visitDefault(expr);
    }
    void handle(const BinaryExpression &expr) {
        if (expr.op != BinaryOperator::LogicalImplication && expr.op != BinaryOperator::LogicalOr &&
            expr.op != BinaryOperator::LogicalAnd) {
            visitDefault(expr);
            return;
        }
        visitWith(expr.right(), expr.left());
        visitWith(expr.left(), expr.right());
    }
    void handle(const ConditionalExpression &expr) {
        for (auto &condition : expr.conditions) {
            condition.expr->visit(*this);
            visitWith(*condition.expr, expr.left());
            visitWith(*condition.expr, expr.right());
        }
    }
    void handle(const ImplicationConstraint &item) {
        item.predicate.visit(*this);
        visitWith(item.predicate, item.body);
    }
    void handle(const ConditionalConstraint &item) {
        item.predicate.visit(*this);
        visitWith(item.predicate, item.ifBody);
        if (item.elseBody)
            visitWith(item.predicate, *item.elseBody);
    }
};

AdviceList inspectNeighbors(const ForeachConstraint &loop, const Report &report) {
    Neighbors visitor;
    visitor.array = rootOf(loop.arrayRef);
    for (auto &dim : loop.loopDims)
        if (dim.loopVar)
            visitor.loopVars.insert(dim.loopVar);
    if (!visitor.array || visitor.loopVars.empty())
        return {};
    loop.body.visit(visitor);
    if (!visitor.found)
        return {};
    auto &select = *visitor.found;
    return {{"KL-RAND-007",
             select.sourceRange.start(),
             report.local("For the first or last element this index is outside the array, and "
                          "randomize() fails. Exclude that element with a condition on the loop "
                          "variable.",
                          "最初か最後の要素では、この添字が配列の範囲外になり、randomize() が"
                          "失敗します。ループ変数の条件で、その要素を除いてください。"),
             {{"array", visitor.array->name},
              {"index", sourceText(select.selector())},
              {"loopVariable", visitor.index->name}},
             {{loop.arrayRef.sourceRange.start(), report.local("foreach array", "走査する配列")}},
             select.sourceRange.end()}};
}

// A test of a handle itself: h != null or plain h.
const Symbol *nonNull(const Expression &expr) {
    auto &plain = expr.unwrapImplicitConversions();
    if (plain.type->isClass())
        return rootOf(plain);
    auto compare = plain.as_if<BinaryExpression>();
    if (!compare || compare->op != BinaryOperator::Inequality)
        return nullptr;
    auto isNull = [](const Expression &side) {
        return side.unwrapImplicitConversions().kind == ExpressionKind::NullLiteral;
    };
    return isNull(compare->right())  ? rootOf(compare->left())
           : isNull(compare->left()) ? rootOf(compare->right())
                                     : nullptr;
}

struct Dereferences : ASTVisitor<Dereferences, VisitFlags::Expressions> {
    const Symbol *handle_;
    bool found = false;
    explicit Dereferences(const Symbol *handle) : handle_(handle) {}
    void handle(const MemberAccessExpression &expr) {
        found |= expr.value().type->isClass() && rootOf(expr.value()) == handle_;
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        found |= call.thisClass() && rootOf(*call.thisClass()) == handle_;
        visitDefault(call);
    }
};

void conjuncts(const Expression &expr, std::vector<const Expression *> &result) {
    auto both = expr.as_if<BinaryExpression>();
    if (both && both->op == BinaryOperator::LogicalAnd) {
        conjuncts(both->left(), result);
        conjuncts(both->right(), result);
    } else
        result.push_back(&expr);
}

// IEEE 1800-2023 18.5.12. An implication or an if removes the constraint when
// its guard is false. A conjunction at the top also demands the guard.
AdviceList inspectNullGuard(const ExpressionConstraint &item, const Report &report) {
    if (item.isSoft)
        return {};
    std::vector<const Expression *> terms;
    conjuncts(item.expr.unwrapImplicitConversions(), terms);
    for (auto test : terms) {
        auto handle = terms.size() > 1 ? nonNull(*test) : nullptr;
        if (!handle)
            continue;
        Dereferences uses(handle);
        for (auto term : terms)
            if (term != test)
                term->visit(uses);
        if (!uses.found)
            continue;
        return {{"KL-RAND-008",
                 test->sourceRange.start(),
                 report.local("With &&, the constraint also demands that the handle is not null, "
                              "so randomize() fails for a null handle. Use if or -> when the "
                              "constraint applies only to an existing object.",
                              "&& で書くと、ハンドルが null でないこと自体が制約になり、"
                              "null のときは randomize() が失敗します。オブジェクトがある"
                              "ときだけの制約なら、if か -> を使ってください。"),
                 {{"handle", handle->name}},
                 {{handle->location, report.local("handle", "ハンドル")}},
                 test->sourceRange.end()}};
    }
    return {};
}
} // namespace

AdviceList inspectConstraintItem(const Constraint &item, const Report &report) {
    if (auto loop = item.as_if<ForeachConstraint>(); loop && report.opts.enabled("KL-RAND-007"))
        return inspectNeighbors(*loop, report);
    if (auto expr = item.as_if<ExpressionConstraint>(); expr && report.opts.enabled("KL-RAND-008"))
        return inspectNullGuard(*expr, report);
    return {};
}

// IEEE 1800-2023 18.5.3. := gives the weight to every value of a range, so a
// range counts as its number of values times the weight.
AdviceList inspectRangeWeight(const DistExpression &expr, const Report &report) {
    const Symbol *anchor = nullptr;
    expr.left().visitSymbolReferences([&](const Expression &, const Symbol &symbol) {
        if (!anchor && symbol.getParentScope())
            anchor = &symbol;
    });
    if (!anchor)
        return {};
    auto number = [&](const Expression &value) -> std::optional<int64_t> {
        EvalContext ctx(*anchor);
        auto constant = value.eval(ctx);
        if (!constant.isInteger() || constant.hasUnknown())
            return std::nullopt;
        return constant.integer().as<int64_t>();
    };
    struct Item {
        const Expression *value;
        int64_t weight, count;
        bool range, perValue;
        double total() const { return double(weight) * (perValue ? double(count) : 1); }
    };
    std::vector<Item> items;
    for (auto &item : expr.items()) {
        if (!item.weight)
            return {};
        auto weight = number(*item.weight->expr);
        if (!weight || *weight < 0)
            return {};
        int64_t count = 1;
        auto range = item.value.as_if<ValueRangeExpression>();
        if (range) {
            auto left = number(range->left()), right = number(range->right());
            if (range->rangeKind != ValueRangeKind::Simple || !left || !right || *left > *right ||
                double(*right) - double(*left) > 4e18)
                return {};
            count = *right - *left + 1;
        }
        items.push_back({&item.value, *weight, count, range != nullptr,
                         item.weight->kind == DistExpression::DistWeight::PerValue});
    }
    double sum = 0;
    for (auto &item : items)
        sum += item.total();
    // The written weights prefer another item, or treat it alike, while the
    // range takes more than half. Equal ranges can mean one uniform set.
    for (auto &wide : items) {
        if (!wide.range || !wide.perValue || wide.count < 2 || wide.total() * 2 <= sum)
            continue;
        for (auto &other : items) {
            const bool alike = other.weight == wide.weight;
            if (&other == &wide || other.weight < wide.weight || other.total() >= wide.total() ||
                (alike && other.range && other.perValue))
                continue;
            auto site = wide.value->sourceRange;
            return {
                {"KL-RAND-009",
                 site.start(),
                 report.local(":= gives this weight to every value of the range, so the range is "
                              "chosen more often than the written weights suggest. Use :/ to give "
                              "the weight to the range as a whole.",
                              ":= は範囲の中の値それぞれに重みを与えます。そのため、この範囲は"
                              "書いた重みの比よりも多く選ばれます。範囲全体に重みを"
                              "与えるなら :/ を使ってください。"),
                 {{"range", sourceText(*wide.value)},
                  {"values", wide.count},
                  {"weight", wide.weight},
                  {"rangeWeight",
                   wide.total() < 9e15 ? Json(wide.count * wide.weight) : Json(wide.total())},
                  {"otherWeight", other.weight}},
                 {{other.value->sourceRange.start(),
                   report.local("item with the smaller share", "割合が小さくなる項目")}},
                 site.end()}};
        }
    }
    return {};
}

namespace {
bool isSizeOf(const Expression &expr, const Symbol &array) {
    auto call = expr.unwrapImplicitConversions().as_if<CallExpression>();
    return call && call->isSystemCall() && call->getSubroutineName() == "size" &&
           !call->arguments().empty() && rootOf(*call->arguments()[0]) == &array;
}

// Collect what the constraints say about the size of one array.
struct SizeBounds : ASTVisitor<SizeBounds, VisitFlags::AllGood> {
    const Symbol &array;
    const Expression *lower = nullptr;
    bool other = false; // an upper bound, an equation or anything else
    explicit SizeBounds(const Symbol &array) : array(array) {}

    void handle(const CallExpression &call) {
        other |= isSizeOf(call, array);
        visitDefault(call);
    }
    void handle(const BinaryExpression &expr) {
        const bool left = isSizeOf(expr.left(), array), right = isSizeOf(expr.right(), array);
        const bool above =
            expr.op == BinaryOperator::GreaterThan || expr.op == BinaryOperator::GreaterThanEqual;
        const bool below =
            expr.op == BinaryOperator::LessThan || expr.op == BinaryOperator::LessThanEqual;
        if (left != right &&
            ((left && above) || (right && below) || expr.op == BinaryOperator::Inequality)) {
            lower = lower ? lower : &expr;
            (left ? expr.right() : expr.left()).visit(*this);
            return;
        }
        visitDefault(expr);
    }
    // Conditions and loop bodies read the size. They do not limit it.
    void handle(const ImplicationConstraint &item) { item.body.visit(*this); }
    void handle(const ConditionalConstraint &item) {
        item.ifBody.visit(*this);
        if (item.elseBody)
            item.elseBody->visit(*this);
    }
    void handle(const ForeachConstraint &) {}
    void handle(const SolveBeforeConstraint &) {}
};

const ClassType *baseOf(const ClassType &type) {
    auto base = type.getBaseClass();
    return base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
}
} // namespace

// IEEE 1800-2023 18.4. A constrained size is a random variable of its own, up
// to the largest int when nothing limits it.
AdviceList inspectArraySize(const ClassType &type, const Report &report) {
    AdviceList result;
    for (auto owner = &type; owner; owner = baseOf(*owner)) {
        for (auto &array : owner->membersOfType<ClassPropertySymbol>()) {
            auto &kind = array.getType().getCanonicalType();
            auto queue = kind.as_if<QueueType>();
            if (array.randMode == RandMode::None ||
                (kind.kind != SymbolKind::DynamicArrayType && (!queue || queue->maxBound)))
                continue;
            SizeBounds own(array), all(array);
            for (auto &block : type.membersOfType<ConstraintBlockSymbol>())
                block.getConstraints().visit(own);
            if (!own.lower || own.other)
                continue;
            for (auto base = baseOf(type); base; base = baseOf(*base))
                for (auto &block : base->membersOfType<ConstraintBlockSymbol>())
                    block.getConstraints().visit(all);
            if (all.other)
                continue;
            auto site = own.lower->sourceRange;
            result.push_back(
                {"KL-RAND-010",
                 site.start(),
                 report.local("The size of this array has no upper bound, so the solver may choose "
                              "a huge size. Add the largest size that the test needs.",
                              "この配列のサイズには上限がないため、非常に大きなサイズが"
                              "選ばれることがあります。テストに必要な最大値も"
                              "制約に加えてください。"),
                 {{"array", array.name}, {"bound", sourceText(*own.lower)}},
                 {{array.location, report.local("random array", "乱数の配列")}},
                 site.end()});
        }
    }
    return result;
}
} // namespace kl
