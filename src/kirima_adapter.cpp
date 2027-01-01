// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "kirima_checks.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryOperator;

bool uvmPackage(const Scope *scope) {
    return scope && scope->asSymbol().kind == SymbolKind::Package &&
           scope->asSymbol().name == "uvm_pkg";
}

// Resolve aliases by identity. Another struct in the same package can have
// identical member names and widths without describing a bus operation.
bool declaredAs(const Type &type, const Scope &pkg, std::string_view name) {
    auto symbol = pkg.find(name);
    auto alias = symbol ? symbol->as_if<TypeAliasType>() : nullptr;
    return alias && &alias->getCanonicalType() == &type.getCanonicalType();
}

const MemberAccessExpression *busField(const Expression &expr, std::string_view name) {
    auto access = expr.unwrapImplicitConversions().as_if<MemberAccessExpression>();
    if (!access || access->member.name != name)
        return nullptr;
    auto &type = access->value().type->getCanonicalType();
    auto pkg = type.getParentScope();
    if (!type.isUnpackedStruct() || !uvmPackage(pkg) || !declaredAs(type, *pkg, "uvm_reg_bus_op"))
        return nullptr;
    if (name == "kind" &&
        (!access->type->isEnum() || !declaredAs(*access->type, *pkg, "uvm_access_e")))
        return nullptr;
    return access;
}

const Symbol *enumerator(const Expression &operand, const MemberAccessExpression &kind) {
    auto &value = operand.unwrapImplicitConversions();
    if (value.kind != ExpressionKind::NamedValue ||
        &value.type->getCanonicalType() != &kind.type->getCanonicalType())
        return nullptr;
    auto symbol = value.getSymbolReference();
    return symbol && symbol->kind == SymbolKind::EnumValue ? symbol : nullptr;
}

std::string_view plainKind(const Symbol &symbol) {
    if (symbol.name == "UVM_BURST_READ")
        return "UVM_READ";
    if (symbol.name == "UVM_BURST_WRITE")
        return "UVM_WRITE";
    return {};
}

// IEEE 1800.2-2020 19.1.2.1 describes the individual bus operation. Its
// enclosing uvm_reg_item can carry the burst kind independently.
Advice burstCheck(const MemberAccessExpression &kind, const Symbol &symbol, const Expression &label,
                  const Report &report) {
    auto site = label.unwrapImplicitConversions().sourceRange;
    return {"KL-UVM-018",
            site.start(),
            report.local("An adapter can receive UVM_READ or UVM_WRITE for individual beats of a "
                         "burst. Check the register item if you need to identify the whole burst.",
                         "バーストでも各ビートは UVM_READ または UVM_WRITE としてアダプタに届く"
                         "場合があります。バーストの識別にはレジスタ項目を確認してください。"),
            {{"package", "uvm_pkg"},
             {"type", "uvm_reg_bus_op"},
             {"member", "kind"},
             {"burstKind", symbol.name},
             {"beatKind", plainKind(symbol)}},
            {{kind.sourceRange.start(), report.local("bus operation kind", "バス操作の種別")}},
            site.end()};
}

struct KindTest {
    const MemberAccessExpression *kind;
    const Symbol *symbol;
    const Expression *label;
};

std::optional<KindTest> kindTest(const BinaryExpression &expr) {
    auto kind = busField(expr.left(), "kind");
    auto &label = kind ? expr.right() : expr.left();
    if (!kind)
        kind = busField(expr.right(), "kind");
    auto symbol = kind ? enumerator(label, *kind) : nullptr;
    if (!symbol)
        return {};
    return KindTest{kind, symbol, &label};
}

void flatten(const Expression &expr, Op op, std::vector<const BinaryExpression *> &terms) {
    auto binary = expr.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (binary && binary->op == op) {
        flatten(binary->left(), op, terms);
        flatten(binary->right(), op, terms);
    } else if (binary)
        terms.push_back(binary);
}

AdviceList truncatedBytes(const BinaryExpression &expr, const Report &report) {
    auto bits = busField(expr.left(), "n_bits");
    if (!bits || !bits->type->isIntegral() || !expr.type->isIntegral())
        return {};
    auto &operand = expr.right().unwrapImplicitConversions();
    if (operand.kind != ExpressionKind::IntegerLiteral) {
        auto s =
            operand.kind == ExpressionKind::NamedValue ? operand.getSymbolReference() : nullptr;
        if (!s || s->kind != SymbolKind::Parameter)
            return {};
    }
    EvalContext ctx(bits->member);
    auto value = expr.right().eval(ctx);
    if (!value.isInteger() || value.hasUnknown() ||
        value.integer().as<int>() != (expr.op == Op::Divide ? 8 : 3))
        return {};
    return {{"KL-UVM-017",
             expr.opRange.start(),
             report.local("This byte count drops any partial byte in uvm_reg_bus_op.n_bits. "
                          "Round up if the last byte must be transferred.",
                          "uvm_reg_bus_op.n_bits の端数が切り捨てられます。最終バイトも転送する"
                          "場合はバイト数を切り上げてください。"),
             {{"package", "uvm_pkg"},
              {"type", "uvm_reg_bus_op"},
              {"member", "n_bits"},
              {"operator", OpInfo::getText(expr.op)},
              {"bitsPerByte", 8}},
             {{bits->sourceRange.start(), report.local("transferred bits", "転送ビット数")}},
             expr.opRange.end()}};
}
} // namespace

AdviceList inspectKirimaFrontdoor(const CallExpression &call, const Report &report) {
    if (!report.opts.enabled("KL-UVM-016") || call.isSystemCall() ||
        call.getSubroutineName() != "set_frontdoor" || call.arguments().size() != 4)
        return {};
    auto &actual = call.arguments()[0]->unwrapImplicitConversions();
    if (actual.kind != ExpressionKind::NullLiteral)
        return {};
    auto method = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!method || !method->getParentScope() || method->flags.has(MethodFlags::Static) ||
        method->subroutineKind != SubroutineKind::Function || !method->getReturnType().isVoid())
        return {};
    auto owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    if (!owner || owner->name != "uvm_reg" || !uvmPackage(owner->getParentScope()))
        return {};
    auto args = method->getArguments();
    auto formal = [&](size_t index, std::string_view name) {
        auto cls = args[index]->getType().getCanonicalType().as_if<ClassType>();
        return cls && cls->name == name && cls->getParentScope() == owner->getParentScope();
    };
    if (args.size() != 4 || !formal(0, "uvm_reg_frontdoor") || !formal(1, "uvm_reg_map") ||
        !args[2]->getType().isString() || !args[3]->getType().isIntegral())
        return {};
    // IEEE 1800.2-2020 18.4.5.2 does not specify the null setter behavior.
    return {
        {"KL-UVM-016",
         actual.sourceRange.start(),
         report.local("Accellera UVM 2020.3.2 dereferences null in uvm_reg.set_frontdoor. "
                      "Check library support before using null to remove the frontdoor.",
                      "Accellera UVM 2020.3.2 の uvm_reg.set_frontdoor は null を参照します。"
                      "null でフロントドアを解除できるか使用中のライブラリを確認してください。"),
         {{"package", "uvm_pkg"},
          {"class", owner->name},
          {"method", method->name},
          {"argumentKind", "null"}},
         {{method->location, report.local("register method", "レジスタのメソッド")}},
         actual.sourceRange.end()}};
}

AdviceList inspectKirimaBus(const BinaryExpression &expr, const Report &report) {
    if (report.opts.enabled("KL-UVM-017") &&
        (expr.op == Op::Divide || expr.op == Op::LogicalShiftRight ||
         expr.op == Op::ArithmeticShiftRight))
        return truncatedBytes(expr, report);
    if (!report.opts.enabled("KL-UVM-018") ||
        (expr.op != Op::Equality && expr.op != Op::Inequality && expr.op != Op::CaseEquality &&
         expr.op != Op::CaseInequality))
        return {};
    auto test = kindTest(expr);
    if (!test || plainKind(*test->symbol).empty())
        return {};
    return {burstCheck(*test->kind, *test->symbol, *test->label, report)};
}

// Comparing with both kinds, as in kind == UVM_WRITE || kind ==
// UVM_BURST_WRITE, accepts every beat just like a case item with both labels.
void groupKirimaKinds(const BinaryExpression &expr, std::set<const Expression *> &grouped) {
    const bool any = expr.op == Op::LogicalOr;
    if (!any && expr.op != Op::LogicalAnd)
        return;
    std::vector<const BinaryExpression *> terms;
    flatten(expr, expr.op, terms);
    std::vector<std::pair<KindTest, const BinaryExpression *>> tests;
    for (auto term : terms) {
        if (any ? term->op != Op::Equality && term->op != Op::CaseEquality
                : term->op != Op::Inequality && term->op != Op::CaseInequality)
            continue;
        if (auto test = kindTest(*term))
            tests.emplace_back(*test, term);
    }
    for (const auto &[burst, term] : tests)
        for (const auto &[plain, _] : tests)
            if (plain.symbol->name == plainKind(*burst.symbol) &&
                plain.kind->isEquivalentTo(*burst.kind))
                grouped.insert(term);
}

AdviceList inspectKirimaBusCase(const CaseStatement &stmt, const Report &report) {
    if (!report.opts.enabled("KL-UVM-018") || stmt.condition != CaseStatementCondition::Normal)
        return {};
    auto kind = busField(stmt.expr, "kind");
    if (!kind)
        return {};
    AdviceList result;
    for (auto &item : stmt.items) {
        std::set<std::string_view> labels;
        for (auto e : item.expressions)
            if (auto s = enumerator(*e, *kind))
                labels.insert(s->name);
        for (auto e : item.expressions) {
            auto s = enumerator(*e, *kind);
            if (s && !plainKind(*s).empty() && !labels.contains(plainKind(*s)))
                result.push_back(burstCheck(*kind, *s, *e, report));
        }
    }
    return result;
}
} // namespace kl
