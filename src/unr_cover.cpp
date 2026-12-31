// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "unr.h"
#include <set>
#include <slang/ast/EvalContext.h>
#include <slang/ast/TimingControl.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
struct BitTest {
    int32_t index;
    unsigned offset;
    bool required;
    SourceRange range;
};

struct Goal {
    unsigned width = 0;
    SourceRange equality;
    uint64_t required = 0;
    std::vector<BitTest> bits;
    std::set<uint64_t> excluded;
    SourceRange lastExclusion;
};

using Goals = std::map<const Symbol *, Goal>;

const Symbol *signal(const Expression &value) {
    if (value.kind != ExpressionKind::NamedValue ||
        !(value.type->isSimpleBitVector() || value.type->isEnum()))
        return nullptr;
    auto symbol = value.getSymbolReference();
    return symbol && (symbol->kind == SymbolKind::Variable || symbol->kind == SymbolKind::Net)
               ? symbol
               : nullptr;
}

void comparison(Goals &goals, const BinaryExpression &cmp, bool exclude) {
    auto a = &cmp.left(), b = &cmp.right();
    if (!signal(a->unwrapImplicitConversions()))
        std::swap(a, b);
    const auto &name = a->unwrapImplicitConversions();
    auto s = signal(name);
    if (!s || name.type->isSigned() || !a->type->isIntegral())
        return;
    auto width = name.type->getBitWidth();
    if (!width || width > 64 || a->type->getBitWidth() < width)
        return;
    EvalContext context(*s);
    auto constant = b->eval(context);
    if (!constant.isInteger() || constant.hasUnknown())
        return;
    auto value = constant.integer().as<uint64_t>();
    // Do not truncate a widened comparison value into the domain of the signal.
    if (!value || (width < 64 && *value >= (uint64_t(1) << width)))
        return;
    auto &goal = goals[s];
    goal.width = width;
    if (exclude) {
        // Bound the number of distinct encodings retained per signal.
        if (width <= 12 && goal.excluded.insert(*value).second)
            goal.lastExclusion = cmp.sourceRange;
    } else {
        goal.equality = cmp.sourceRange;
        goal.required = *value;
    }
}

// Only descend into mandatory terms at this sample. By De Morgan's law
// !(a || b) requires both !a and !b, but !(a && b) does not.
void collect(const Expression &expr, bool negated, Goals &goals) {
    const auto &value = expr.unwrapImplicitConversions();
    if (auto op = value.as_if<UnaryExpression>(); op && op->op == UnaryOperator::LogicalNot) {
        collect(op->operand(), !negated, goals);
        return;
    }
    if (auto op = value.as_if<BinaryExpression>()) {
        if (op->op == (negated ? BinaryOperator::LogicalOr : BinaryOperator::LogicalAnd)) {
            collect(op->left(), negated, goals);
            collect(op->right(), negated, goals);
        } else if (op->op == BinaryOperator::Equality || op->op == BinaryOperator::Inequality)
            comparison(goals, *op, negated != (op->op == BinaryOperator::Inequality));
        return;
    }
    if (auto bit = value.as_if<ElementSelectExpression>()) {
        auto s = signal(bit->value());
        if (!s || !bit->value().type->isSimpleBitVector())
            return;
        EvalContext context(*s);
        auto index = bit->selector().eval(context);
        if (!index.isInteger() || index.hasUnknown())
            return;
        auto i = index.integer().as<int32_t>();
        auto range = bit->value().type->getFixedRange();
        if (i && range.containsPoint(*i))
            goals[s].bits.push_back(
                {*i, unsigned(range.translateIndex(*i)), !negated, value.sourceRange});
    }
}
} // namespace

AdviceList inspectUnrCover(const ConcurrentAssertionStatement &stmt, const Report &report) {
    if (stmt.assertionKind != AssertionKind::CoverProperty)
        return {};
    auto spec = stmt.propertySpec.as_if<ClockingAssertionExpr>();
    auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    auto clk = signal(event->expr.unwrapImplicitConversions());
    if (!clk || event->expr.type->getBitWidth() != 1)
        return {};
    auto disable = spec->expr.as_if<DisableIffAssertionExpr>();
    auto term = (disable ? disable->expr : spec->expr).as_if<SimpleAssertionExpr>();
    if (!term || term->repetition)
        return {};
    Goals goals;
    collect(term->expr, false, goals);
    auto clock = std::string(event->edge == EdgeKind::PosEdge ? "posedge " : "negedge ") +
                 std::string(clk->name);
    AdviceList result;
    for (const auto &[s, goal] : goals) {
        if (goal.width == 0)
            continue;
        if (report.opts.enabled("KL-COV-004") && goal.equality.start()) {
            for (auto &bit : goal.bits) {
                if (((goal.required >> bit.offset) & 1) == bit.required)
                    continue;
                result.push_back(
                    {"KL-COV-004",
                     bit.range.start(),
                     report.local("The whole-vector comparison and this bit test require opposite "
                                  "values in the same cover sample. Check the intended transition.",
                                  "同じカバーのサンプルで、ベクトル全体の比較とこのビット条件が"
                                  "逆の値を要求します。測定したい遷移を確認してください。"),
                     {{"clock", clock},
                      {"signal", s->name},
                      {"width", goal.width},
                      {"value", goal.required},
                      {"index", bit.index},
                      {"lsbOffset", bit.offset},
                      {"requiredBit", bit.required ? 1 : 0}},
                     {{goal.equality.start(),
                       report.local("whole-vector comparison", "ベクトル全体の比較")},
                      {s->location, report.local("signal declaration", "信号の宣言")}},
                     bit.range.end()});
                break;
            }
        }
        // Count encodings, not enum members. With logical equality, unknown bits
        // cannot make every comparison to the binary domain definitively false.
        if (report.opts.enabled("KL-COV-005") && goal.width <= 12 &&
            goal.excluded.size() == (size_t(1) << goal.width)) {
            result.push_back(
                {"KL-COV-005",
                 goal.lastExclusion.start(),
                 report.local("This cover excludes every binary encoding. X or Z cannot make all "
                              "logical inequalities true. Review the default-state target.",
                              "このカバーはすべての 2 値パターンを除外します。X や Z を含めても、"
                              "すべての不等式は同時に真になりません。測定条件を確認してください。"),
                 {{"clock", clock},
                  {"signal", s->name},
                  {"width", goal.width},
                  {"excludedValues", goal.excluded.size()}},
                 {{s->location, report.local("signal declaration", "信号の宣言")}},
                 goal.lastExclusion.end()});
        }
    }
    return result;
}

} // namespace kl
