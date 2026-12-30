// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
bool reportsError(const Statement &s) {
    if (auto block = s.as_if<BlockStatement>())
        return block->blockKind == StatementBlockKind::Sequential && reportsError(block->body);
    if (auto list = s.as_if<StatementList>())
        return list->list.size() == 1 && reportsError(*list->list.front());
    auto stmt = s.as_if<ExpressionStatement>();
    auto call = stmt ? stmt->expr.as_if<CallExpression>() : nullptr;
    return call && call->isSystemCall() &&
           (call->getSubroutineName() == "$error" || call->getSubroutineName() == "$fatal");
}

class Rules : public ASTVisitor<Rules, VisitFlags::AllGood> {
    Context &ctx;
    Report &report;

  public:
    explicit Rules(Context &c) : ctx(c), report(c.report) {}

    void handle(const BinaryExpression &expr) {
        if (report.opts.profile == "rtl" && expr.op == BinaryOperator::ArithmeticShiftRight)
            checkShift(expr);
        visitDefault(expr);
    }

    void handle(const ConditionalStatement &stmt) {
        if (report.opts.profile == "tb" && stmt.conditions.size() == 1 &&
            !stmt.conditions[0].pattern && reportsError(stmt.ifTrue)) {
            const auto &cond = stmt.conditions[0].expr->unwrapImplicitConversions();
            if (auto cmp = cond.as_if<BinaryExpression>();
                cmp && cmp->op == BinaryOperator::Inequality)
                checkComparison(*cmp);
        }
        visitDefault(stmt);
    }

  private:
    void checkShift(const BinaryExpression &expr) {
        const auto &left = expr.left();
        auto part = left.unwrapImplicitConversions().as_if<RangeSelectExpression>();
        if (!part || left.type->isSigned() || !part->value().type->isIntegral() ||
            !part->value().type->isSigned() || part->type->isSigned())
            return;

        auto site = expr.opRange.start();
        auto &f = report.add(
            "KL-RTL-001",
            report.local(
                "The part-select drops the sign, so >>> shifts in zeros. For sign extension cast "
                "the slice with $signed before shifting. For zero fill use >>.",
                "部分選択で符号が失われ、>>> はゼロ埋めします。符号拡張するならシフト前に $signed "
                "で変換し、ゼロ埋めなら >> を使います。"),
            ctx.location(site));
        f["evidence"] = {{"operator", ">>>"},
                         {"sourceType", part->value().type->toString()},
                         {"selectedType", part->type->toString()},
                         {"effectiveType", left.type->toString()}};
        ctx.macroOrigin(f, site);
        ctx.relate(f, part->sourceRange.start(),
                   report.local("unsigned part-select", "符号なしの部分選択"));
        if (auto symbol = part->value().getSymbolReference())
            ctx.relate(f, symbol->location, report.local("signed source", "符号付きの宣言"));
        if (auto d = ctx.find("unsigned-arith-shift", left.sourceRange.start()))
            ctx.merge(f, *d);
    }

    void checkComparison(const BinaryExpression &cmp) {
        auto &a = cmp.left().unwrapImplicitConversions();
        auto &b = cmp.right().unwrapImplicitConversions();
        if (!a.type->isIntegral() || !b.type->isIntegral() ||
            (!a.type->isFourState() && !b.type->isFourState()))
            return;
        auto site = cmp.opRange.start();
        auto &f = report.add(
            "KL-TB-001",
            report.local(
                "When != evaluates to X the error branch is skipped. Check both operands with "
                "$isunknown to reject all X/Z values, or use !== to accept matching X/Z bits.",
                "!= が X になるとエラー処理に入りません。X/Z を禁止するなら両辺を $isunknown "
                "で調べ、同じ X/Z を一致とするなら !== を検討します。"),
            ctx.location(site));
        f["evidence"] = {{"operator", "!="},
                         {"leftType", a.type->toString()},
                         {"rightType", b.type->toString()},
                         {"fourState", true}};
        ctx.macroOrigin(f, site);
        for (auto operand : {&a, &b}) {
            if (auto symbol = operand->getSymbolReference(); symbol && operand->type->isFourState())
                ctx.relate(f, symbol->location,
                           report.local("four-state operand", "4 値オペランドの宣言"));
        }
    }
};
} // namespace

void runRules(Context &context, const RootSymbol &root) {
    Rules visitor(context);
    root.visit(visitor);
}
} // namespace kl
