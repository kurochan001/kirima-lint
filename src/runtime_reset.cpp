// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <slang/ast/Compilation.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssertionExpr.h>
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

// Any true term of a top-level OR disables the property on its own.
void visitTerms(const Expression &condition, function_ref<void(const Expression &)> inspect) {
    auto either = condition.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (either && either->op == BinaryOperator::LogicalOr) {
        visitTerms(either->left(), inspect);
        visitTerms(either->right(), inspect);
    } else
        inspect(condition);
}

// The level that a comparison with 0 or 1 selects, as in rst_n !== '0.
std::optional<bool> comparedWith(const Expression &operand, EvalContext &eval) {
    auto value = operand.eval(eval);
    if (!value.isInteger() || value.integer().hasUnknown())
        return {};
    auto number = value.integer().as<uint64_t>();
    if (!number || *number > 1)
        return {};
    return *number == 1;
}

// A one-bit signal, its negation, or a comparison of either with a constant
// states the level that disables the property.
std::optional<Level> disabledAt(const Expression &condition, EvalContext &eval) {
    auto &expr = condition.unwrapImplicitConversions();
    if (auto unary = expr.as_if<UnaryExpression>()) {
        // At a greater width ~ also inverts the extension, so the result is never 0.
        if (unary->op != UnaryOperator::LogicalNot &&
            (unary->op != UnaryOperator::BitwiseNot || expr.type->getBitWidth() != 1))
            return {};
        auto level = disabledAt(unary->operand(), eval);
        if (level)
            level->high = !level->high;
        return level;
    }
    if (auto compare = expr.as_if<BinaryExpression>()) {
        const bool equal =
            compare->op == BinaryOperator::Equality || compare->op == BinaryOperator::CaseEquality;
        if (!equal && compare->op != BinaryOperator::Inequality &&
            compare->op != BinaryOperator::CaseInequality)
            return {};
        for (auto [signal, constant] : {std::pair{&compare->left(), &compare->right()},
                                        std::pair{&compare->right(), &compare->left()}}) {
            auto level = disabledAt(*signal, eval);
            // A signed bit would become -1 when it is extended.
            if (!level || (signal->type->getBitWidth() != 1 &&
                           signal->unwrapImplicitConversions().type->isSigned()))
                continue;
            if (auto one = comparedWith(*constant, eval)) {
                if (*one != equal)
                    level->high = !level->high;
                return level;
            }
        }
        return {};
    }
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isIntegral() ||
        expr.type->getBitWidth() != 1)
        return {};
    return Level{expr.getSymbolReference(), true};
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
