// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/LoopStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

std::optional<Advice> inspectUvm(const ExpressionStatement &stmt, const Context &ctx) {
    auto &report = ctx.report;
    auto call = stmt.expr.as_if<CallExpression>();
    if (!call || call->isSystemCall())
        return {};
    auto method = std::get<const SubroutineSymbol *>(call->subroutine);
    if (!method || method->subroutineKind != SubroutineKind::Function ||
        !method->getReturnType().isIntegral() || method->getReturnType().getBitWidth() != 1 ||
        !method->getParentScope())
        return {};
    auto owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    if (!owner || !owner->getParentScope())
        return {};
    auto &package = owner->getParentScope()->asSymbol();
    if (package.kind != SymbolKind::Package || package.name != "uvm_pkg")
        return {};

    auto args = method->getArguments();
    bool config = owner->name == "uvm_config_db" && owner->genericClass && method->name == "get" &&
                  method->flags.has(MethodFlags::Static) && args.size() == 4 &&
                  args[1]->getType().isString() && args[2]->getType().isString() &&
                  args[3]->direction == ArgumentDirection::InOut;
    bool compare = owner->name == "uvm_object" && method->name == "compare" &&
                   !method->flags.has(MethodFlags::Static) && args.size() == 2 &&
                   &args[0]->getType().getCanonicalType() == owner;
    if (!config && !compare)
        return {};
    std::string id = config ? "KL-UVM-001" : "KL-UVM-002";
    if (!report.opts.enabled(id))
        return {};
    auto site = call->sourceRange.start();
    bool discarded =
        stmt.syntax && stmt.syntax->kind == syntax::SyntaxKind::VoidCastedCallStatement;
    if (!discarded && !ctx.find("unused-result", site))
        return {};
    auto message =
        config
            ? report.local("The uvm_config_db::get result is discarded. Check the return value for "
                           "required settings and confirm the fallback for optional settings.",
                           "uvm_config_db::get の戻り値を破棄しています。必須設定なら成否を、"
                           "任意設定なら未取得時の既定値を確認してください。")
            : report.local(
                  "The uvm_object::compare result is discarded. Check how a mismatch reaches "
                  "the test verdict, including any custom reporting.",
                  "uvm_object::compare の戻り値を破棄しています。独自の報告処理を含め、"
                  "不一致がテストの合否に届くか確認してください。");
    Advice item{id,
                site,
                std::move(message),
                {{"package", package.name},
                 {"class", owner->name},
                 {"method", method->name},
                 {"use", discarded ? "void-cast" : "unused"}},
                {{method->location, report.local("resolved method", "解決先のメソッド")}}};
    if (config && call->arguments().size() == 4)
        item.related.emplace_back(call->arguments().back()->sourceRange.start(),
                                  report.local("configuration destination", "設定の取得先"));
    item.end = invocationRange(*call).end();
    return item;
}

namespace {
const Symbol *uvmPackage(const Type &type, std::string_view name) {
    auto cls = type.getCanonicalType().as_if<ClassType>();
    if (!cls || cls->name != name || !cls->getParentScope())
        return nullptr;
    auto &pkg = cls->getParentScope()->asSymbol();
    return pkg.kind == SymbolKind::Package && pkg.name == "uvm_pkg" ? &pkg : nullptr;
}

// Only phase.<method>(this) with the library defaults. A different receiver,
// object, count or an expression with side effects needs a wider path model.
const CallExpression *objection(const Statement &stmt, std::string_view name,
                                const FormalArgumentSymbol &phase, const VariableSymbol &self,
                                const Symbol &pkg) {
    auto expr = stmt.as_if<ExpressionStatement>();
    auto call = expr ? expr->expr.as_if<CallExpression>() : nullptr;
    if (!call || call->isSystemCall() || !call->thisClass() ||
        call->thisClass()->unwrapImplicitConversions().getSymbolReference() != &phase)
        return nullptr;
    auto method = std::get<const SubroutineSymbol *>(call->subroutine);
    if (!method || method->name != name || method->subroutineKind != SubroutineKind::Function ||
        method->flags.has(MethodFlags::Static) || !method->getReturnType().isVoid() ||
        !method->getParentScope() ||
        &method->getParentScope()->asSymbol() != &phase.getType().getCanonicalType())
        return nullptr;
    auto args = call->arguments();
    auto params = method->getArguments();
    if (args.size() != 3 || params.size() != 3 ||
        uvmPackage(params[0]->getType(), "uvm_object") != &pkg ||
        args[0]->unwrapImplicitConversions().getSymbolReference() != &self ||
        !params[1]->getType().isString() || args[1] != params[1]->getDefaultValue() ||
        !params[2]->getType().isIntegral() || args[2] != params[2]->getDefaultValue())
        return nullptr;
    if (args[1]->unwrapImplicitConversions().kind != ExpressionKind::StringLiteral)
        return nullptr;
    auto count = args[2]->unwrapImplicitConversions().as_if<IntegerLiteral>();
    if (!count || count->getValue().as<int>() != 1)
        return nullptr;
    return call;
}
} // namespace

std::optional<Advice> inspectObjection(const SubroutineSymbol &task, const Context &ctx) {
    if (task.name != "run_phase" || task.subroutineKind != SubroutineKind::Task || !task.thisVar ||
        !task.getParentScope() || task.getArguments().size() != 1)
        return {};
    auto owner = task.getParentScope()->asSymbol().as_if<ClassType>();
    auto &phase = *task.getArguments().front();
    auto pkg = uvmPackage(phase.getType(), "uvm_phase");
    if (!owner || !pkg || phase.direction != ArgumentDirection::In)
        return {};
    auto component = owner;
    while (component && uvmPackage(*component, "uvm_component") != pkg) {
        auto base = component->getBaseClass();
        component = base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
    }
    if (!component)
        return {};

    auto body = sequenceBody(task.getBody()).as_if<StatementList>();
    if (!body || body->list.size() != 3)
        return {};
    auto branch = body->list[1]->as_if<ConditionalStatement>();
    if (!branch || branch->ifFalse || branch->conditions.size() != 1 ||
        branch->conditions.front().pattern)
        return {};
    auto early = sequenceBody(branch->ifTrue).as_if<ReturnStatement>();
    if (!early || early->expr)
        return {};
    auto &guard = branch->conditions.front().expr->unwrapImplicitConversions();
    auto flag = guard.getThisMemberReference();
    if (!flag || !guard.type->isIntegral() || guard.type->getBitWidth() != 1 ||
        flag->flags.has(VariableFlags::Const))
        return {};
    auto raise = objection(*body->list[0], "raise_objection", phase, *task.thisVar, *pkg);
    auto drop = objection(*body->list[2], "drop_objection", phase, *task.thisVar, *pkg);
    if (!raise || !drop)
        return {};
    for (auto site :
         {raise->sourceRange.start(), branch->sourceRange.start(), guard.sourceRange.start(),
          early->sourceRange.start(), drop->sourceRange.start()})
        if (ctx.sm.isMacroLoc(site) || !ctx.applies(site, "KL-UVM-003"))
            return {};
    const auto &report = ctx.report;
    return Advice{
        "KL-UVM-003",
        early->sourceRange.start(),
        report.local("This return bypasses drop_objection after raise_objection. "
                     "Check who drops the objection on this path.",
                     "この return は raise_objection 後の drop_objection を飛ばします。"
                     "この経路で誰が objection を解放するか確認してください。"),
        {{"package", pkg->name},
         {"class", owner->name},
         {"task", task.name},
         {"phase", phase.name},
         {"object", "this"},
         {"condition", flag->name}},
        {{raise->sourceRange.start(), report.local("objection raised", "objection の開始")},
         {guard.sourceRange.start(), report.local("return condition", "戻り条件")},
         {drop->sourceRange.start(), report.local("skipped drop", "飛ばす解放処理")}}};
}
} // namespace kl
