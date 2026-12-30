// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/expressions/CallExpression.h>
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
} // namespace kl
