// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const SubroutineSymbol *userMethod(const CallExpression &call) {
    return call.isSystemCall() ? nullptr : std::get<const SubroutineSymbol *>(call.subroutine);
}

const VariableSymbol *localHandle(const Expression &expr) {
    auto symbol = expr.kind == ExpressionKind::NamedValue ? expr.getSymbolReference() : nullptr;
    if (!symbol || symbol->kind != SymbolKind::Variable || !expr.type->isClass())
        return nullptr;
    auto &var = symbol->as<VariableSymbol>();
    if (var.lifetime != VariableLifetime::Automatic)
        return nullptr;
    return &var;
}
} // namespace

AdviceList inspectFork(const BlockStatement &block, const Report &report) {
    if (block.blockKind == StatementBlockKind::Sequential)
        return {};
    auto list = block.body.as_if<StatementList>();
    if (!list)
        return {};
    // Count direct, independent children. Two sequential calls in one child
    // or unrelated calls into separate instances do not form a pair.
    std::map<const SubroutineSymbol *, std::vector<SourceLocation>> calls;
    for (auto stmt : list->list) {
        auto expr = stmt->as_if<ExpressionStatement>();
        auto call = expr ? expr->expr.as_if<CallExpression>() : nullptr;
        auto task = call ? userMethod(*call) : nullptr;
        if (!task || task->subroutineKind != SubroutineKind::Task ||
            task->defaultLifetime != VariableLifetime::Static || task->getArguments().empty() ||
            !task->getParentScope() || call->thisClass())
            continue;
        auto body = task->getParentScope()->asSymbol().as_if<InstanceBodySymbol>();
        if (!body || body->getDefinition().definitionKind != DefinitionKind::Module)
            continue;
        calls[task].push_back(call->sourceRange.start());
    }
    AdviceList result;
    for (const auto &[task, sites] : calls) {
        if (sites.size() < 2)
            continue;
        Advice item{
            "KL-TB-004",
            sites.front(),
            report.local("Fork branches call the same static task. If calls overlap, "
                         "arguments share storage. Check whether automatic is intended.",
                         "fork の別の枝から同じ static task を呼びます。実行が重なると"
                         "引数の記憶域を共有します。automatic の必要性を確認してください。"),
            {{"task", task->name}, {"lifetime", "static"}, {"calls", sites.size()}},
            {{task->location, report.local("task declaration", "タスクの宣言")}}};
        for (size_t i = 1; i < sites.size(); ++i)
            item.related.emplace_back(sites[i], report.local("other fork branch", "別の分岐"));
        result.push_back(std::move(item));
    }
    return result;
}

AdviceList inspectDispatch(const CallExpression &call, const Report &report) {
    auto method = userMethod(call);
    auto var = call.thisClass() ? localHandle(*call.thisClass()) : nullptr;
    if (!var || !method || method->isVirtual() ||
        method->flags.has(MethodFlags::Static | MethodFlags::Constructor))
        return {};
    auto init = var->getInitializer();
    auto base = var->getType().getCanonicalType().as_if<ClassType>();
    if (!init || !base)
        return {};
    auto actual = init->unwrapImplicitConversions().type->getCanonicalType().as_if<ClassType>();
    if (!actual || !actual->getBaseClass() || &actual->getBaseClass()->getCanonicalType() != base)
        return {};
    auto other = actual->find(method->name);
    auto hiding = other ? other->as_if<SubroutineSymbol>() : nullptr;
    if (!hiding || hiding == method || hiding->getParentScope() != actual ||
        hiding->flags.has(MethodFlags::Static | MethodFlags::Constructor))
        return {};
    return {
        {"KL-TB-005",
         call.sourceRange.start(),
         report.local("This handle was initialized from a derived class. The non-virtual call "
                      "uses the base method. Check whether dispatch by object type is intended.",
                      "派生型から初期化したハンドルです。非 virtual 呼び出しは基底側の"
                      "メソッドを使います。オブジェクトの型で切り替える意図か確認してください。"),
         {{"handleType", base->name}, {"initializerType", actual->name}, {"method", method->name}},
         {{var->location, report.local("handle declaration", "ハンドルの宣言")},
          {method->location, report.local("resolved base method", "解決先の基底メソッド")},
          {hiding->location, report.local("derived method", "派生メソッド")}},
         invocationRange(call).end()}};
}

// IEEE 1800-2023 8.9, 8.10 and 8.25. Static members, parameters and
// enumerators belong to the class, so a null handle can still name them.
static bool needsObject(const Symbol &member) {
    if (auto property = member.as_if<ClassPropertySymbol>())
        return property->lifetime != VariableLifetime::Static;
    if (auto method = member.as_if<SubroutineSymbol>())
        return !method->flags.has(MethodFlags::Static);
    return member.kind != SymbolKind::Parameter && member.kind != SymbolKind::EnumValue;
}

AdviceList inspectHandle(const Expression &object, const Symbol &member, SourceLocation use,
                         const Context &ctx) {
    if (!needsObject(member))
        return {};
    auto var = localHandle(object);
    if (!var || var->getInitializer() || !ctx.find("unassigned-variable", var->location))
        return {};
    const auto &report = ctx.report;
    return {{"KL-TB-006",
             use,
             report.local("No assignment was found for this local class handle before member use. "
                          "Check how the object is provided.",
                          "メンバー参照に使うローカルのクラスハンドルに代入が見つかりません。"
                          "オブジェクトの取得方法を確認してください。"),
             {{"handle", var->name},
              {"type", var->getType().toString()},
              {"diagnostic", "unassigned-variable"}},
             {{var->location, report.local("handle declaration", "ハンドルの宣言")}}}};
}

AdviceList inspectWildcard(const BinaryExpression &expr, const Report &report) {
    if (expr.op != BinaryOperator::WildcardEquality &&
        expr.op != BinaryOperator::WildcardInequality)
        return {};
    const auto &a = expr.left().unwrapImplicitConversions();
    const auto &b = expr.right().unwrapImplicitConversions();
    auto literal = a.as_if<IntegerLiteral>();
    auto fill = a.as_if<UnbasedUnsizedIntegerLiteral>();
    bool unknown =
        (literal && literal->getValue().hasUnknown()) || (fill && fill->getValue().hasUnknown());
    auto data = b.kind == ExpressionKind::NamedValue ? b.getSymbolReference() : nullptr;
    if (!unknown || !data ||
        (data->kind != SymbolKind::Variable && data->kind != SymbolKind::Net &&
         data->kind != SymbolKind::FormalArgument))
        return {};
    return {{"KL-TB-007",
             expr.opRange.start(),
             report.local("Only the right operand supplies wildcard bits. Check the X/Z literal "
                          "on the left before relying on this comparison.",
                          "ワイルドカードになるのは右辺のビットです。左辺のリテラルにある "
                          "X/Z をマスクとして扱う意図か確認してください。"),
             {{"operator", expr.op == BinaryOperator::WildcardEquality ? "==?" : "!=?"},
              {"maskSide", "right"},
              {"rightOperand", data->name}},
             {{a.sourceRange.start(), report.local("literal with X/Z", "X/Z を含むリテラル")},
              {data->location, report.local("right operand", "右辺の宣言")}}}};
}

AdviceList inspectForce(const ProceduralAssignStatement &stmt, const ProceduralBlockSymbol &proc,
                        const Report &report) {
    auto assign = stmt.assignment.as_if<AssignmentExpression>();
    if (!stmt.isForce || !assign || !proc.getParentScope())
        return {};
    auto owner = proc.getParentScope()->getContainingInstance();
    auto ref = assign->left().as_if<HierarchicalValueExpression>();
    if (!owner || !ref || !ref->symbol.getParentScope())
        return {};
    auto target = ref->symbol.getParentScope()->getContainingInstance();
    if (!target || owner == target)
        return {};
    auto name = owner->getDefinition().name;
    auto first = ref->syntax ? ref->syntax->getFirstToken().valueText() : std::string_view();
    bool matches = !first.empty() && first == name;
    auto path = ref->symbol.getHierarchicalPath();
    auto message =
        report.local("Check the resolved force target ", "force の解決先を確認してください　") +
        path;
    if (matches)
        message += report.local(". The first component matches the enclosing module name.",
                                "。先頭の名前は所属モジュール名と一致します。");
    return {{"KL-TB-009",
             ref->sourceRange.start(),
             std::move(message),
             {{"resolvedTarget", path}, {"module", name}, {"modulePrefix", matches}},
             {{ref->symbol.location, report.local("target declaration", "対象の宣言")}}}};
}
} // namespace kl
