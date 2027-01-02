// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <array>
#include <slang/ast/Compilation.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// A named property binds to an instance. Follow it to the expanded body, so
// that formal arguments have been replaced by the actual signals.
const DisableIffAssertionExpr *disableOf(const AssertionExpr &spec) {
    auto expr = &spec;
    while (true) {
        if (auto clocked = expr->as_if<ClockingAssertionExpr>()) {
            expr = &clocked->expr;
            continue;
        }
        auto simple = expr->as_if<SimpleAssertionExpr>();
        auto named = simple && !simple->repetition
                         ? simple->expr.as_if<AssertionInstanceExpression>()
                         : nullptr;
        if (!named)
            return expr->as_if<DisableIffAssertionExpr>();
        expr = &named->body;
    }
}

struct Level {
    const Symbol *signal;
    bool high;
};

// What an expression is worth while a one-bit signal is 0 and while it is 1.
struct Values {
    const Symbol *signal;
    std::array<SVInt, 2> at;
};

// Any true term of a top-level OR disables the property on its own.
void visitTerms(const Expression &condition, function_ref<void(const Expression &)> inspect) {
    auto either = condition.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (either && either->op == BinaryOperator::LogicalOr) {
        visitTerms(either->left(), inspect);
        visitTerms(either->right(), inspect);
    } else
        inspect(condition);
}

// Follow a one-bit signal through negation and a comparison with a constant.
std::optional<Values> valuesOf(const Expression &expr, EvalContext &eval) {
    if (!expr.type->isIntegral())
        return {};
    const auto width = expr.type->getBitWidth();
    const bool isSigned = expr.type->isSigned();
    if (auto conv = expr.as_if<ConversionExpression>()) {
        auto values = conv->isImplicit() ? valuesOf(conv->operand(), eval) : std::nullopt;
        if (!values)
            return {};
        for (auto &value : values->at) {
            // IEEE 1800-2023 11.8.2. The context extends with the sign of its result.
            if (conv->conversionKind == ConversionKind::Propagated)
                value.setSigned(isSigned);
            value = value.resize(width);
            value.setSigned(isSigned);
        }
        return values;
    }
    if (auto unary = expr.as_if<UnaryExpression>()) {
        const bool logical = unary->op == UnaryOperator::LogicalNot;
        auto values = logical || unary->op == UnaryOperator::BitwiseNot
                          ? valuesOf(unary->operand(), eval)
                          : std::nullopt;
        if (!values)
            return {};
        for (auto &value : values->at)
            value = logical ? SVInt(!value) : ~value;
        return values;
    }
    if (auto compare = expr.as_if<BinaryExpression>()) {
        const bool equal =
            compare->op == BinaryOperator::Equality || compare->op == BinaryOperator::CaseEquality;
        if (!equal && compare->op != BinaryOperator::Inequality &&
            compare->op != BinaryOperator::CaseInequality)
            return {};
        for (auto [signal, constant] : {std::pair{&compare->left(), &compare->right()},
                                        std::pair{&compare->right(), &compare->left()}}) {
            auto values = valuesOf(*signal, eval);
            if (!values)
                continue;
            auto other = constant->eval(eval);
            if (!other.isInteger() || other.integer().hasUnknown())
                continue;
            for (auto &value : values->at)
                value = SVInt(logic_t(exactlyEqual(value, other.integer()) == equal));
            return values;
        }
        return {};
    }
    if (expr.kind != ExpressionKind::NamedValue || width != 1)
        return {};
    return Values{expr.getSymbolReference(), {SVInt(1, 0, isSigned), SVInt(1, 1, isSigned)}};
}

// The level that disables the property. A condition that holds at both levels,
// or at neither, does not depend on the signal.
std::optional<Level> disabledAt(const Expression &condition, EvalContext &eval) {
    auto values = valuesOf(condition, eval);
    if (!values)
        return {};
    const bool low(values->at[0].reductionOr()), high(values->at[1].reductionOr());
    return low == high ? std::nullopt : std::optional(Level{values->signal, high});
}
} // namespace

AdviceList inspectResetPolarity(const InstanceBodySymbol &body, const Report &report) {
    std::map<const Symbol *, AsyncReset> resets;
    std::set<const Symbol *> ambiguous;
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (auto reset = asyncReset(proc, body)) {
            auto [it, added] = resets.try_emplace(reset->signal, *reset);
            if (!added && it->second.activeLow != reset->activeLow)
                ambiguous.insert(reset->signal);
        }
    }
    AdviceList result;
    if (resets.empty())
        return result;
    EvalContext eval(ASTContext(body, LookupLocation::max));
    auto inspectTerm = [&](const Expression &condition, SourceLocation assertion) {
        auto level = disabledAt(condition, eval);
        auto it = level ? resets.find(level->signal) : resets.end();
        if (it == resets.end() || ambiguous.contains(level->signal) ||
            level->high != it->second.activeLow)
            return;
        auto &reset = it->second;
        auto site = condition.sourceRange;
        result.push_back(
            {"KL-SVA-017",
             site.start(),
             report.local("This condition disables the assertion while the reset is released. "
                          "Registers in this module reset at the opposite level.",
                          "リセット解除中にアサーションが無効になります。"
                          "同じモジュールのレジスタは逆のレベルでリセットされます。"),
             {{"reset", reset.signal->name},
              {"activeLow", reset.activeLow},
              {"disabledWhen", level->high ? "1" : "0"}},
             {{reset.site, report.local("register reset condition", "レジスタのリセット条件")},
              {assertion, report.local("disabled assertion", "無効になるアサーション")}},
             site.end()});
    };
    auto inspect = [&](const Expression &condition, SourceLocation assertion) {
        visitTerms(condition, [&](const Expression &term) { inspectTerm(term, assertion); });
    };
    auto fallback = body.getCompilation().getDefaultDisable(body);
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        auto stmt = proc.isFromAssertion
                        ? sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>()
                        : nullptr;
        if (!stmt)
            continue;
        if (auto disable = disableOf(stmt->propertySpec))
            inspect(disable->condition, stmt->sourceRange.start());
        else if (fallback) {
            inspect(*fallback, stmt->sourceRange.start());
            fallback = nullptr; // One default covers every later assertion.
        }
    }
    return result;
}
} // namespace kl
