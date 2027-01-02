// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "uvm_contracts.h"
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
bool libraryType(const Type &type, const Scope *pkg, std::string_view name) {
    auto cls = type.getCanonicalType().as_if<ClassType>();
    return cls && cls->name == name && cls->getParentScope() == pkg;
}

bool extends(const ClassType &type, const Scope *pkg, std::string_view name) {
    for (auto cls = &type; cls;) {
        if (libraryType(*cls, pkg, name))
            return true;
        auto base = cls->getBaseClass();
        cls = base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
    }
    return false;
}

std::optional<Advice> checkItem(const CallExpression &call, const SubroutineSymbol &method,
                                const ClassType &owner, const Report &report) {
    auto pkg = owner.getParentScope();
    auto params = method.getArguments();
    const bool start = method.name == "start_item";
    if ((!start && method.name != "finish_item") || method.subroutineKind != SubroutineKind::Task ||
        method.flags.has(MethodFlags::Static) || params.size() != (start ? 3u : 2u) ||
        call.arguments().size() != params.size() ||
        !libraryType(params[0]->getType(), pkg, "uvm_sequence_item") ||
        !params[1]->getType().isIntegral() ||
        (start && !libraryType(params[2]->getType(), pkg, "uvm_sequencer_base")))
        return {};

    // Binding upcasts a sequence to an item. Recover the actual argument's
    // static type, without guessing what a general item handle holds at runtime.
    auto &arg = call.arguments()[0]->unwrapImplicitConversions();
    const bool isNull = arg.kind == ExpressionKind::NullLiteral;
    auto cls = arg.type->getCanonicalType().as_if<ClassType>();
    if (!isNull && (!cls || !extends(*cls, pkg, "uvm_sequence_base")))
        return {};

    auto message =
        std::string(method.name) +
        (isNull ? report.local(" requires a non-null sequence item.",
                               " には null 以外のシーケンスアイテムを渡してください。")
                : report.local(
                      " expects an item. Use start() to run a child sequence.",
                      " の引数はアイテムです。子シーケンスの実行には start() を使ってください。"));
    Advice item{"KL-UVM-006",
                arg.sourceRange.start(),
                std::move(message),
                {{"package", "uvm_pkg"},
                 {"class", owner.name},
                 {"method", method.name},
                 {"argumentKind", isNull ? "null" : "sequence"},
                 {"argumentType", isNull ? "null" : cls->name}},
                {{method.location, report.local("resolved method", "解決先のメソッド")}},
                arg.sourceRange.end()};
    if (cls)
        item.related.emplace_back(cls->location, report.local("sequence type", "シーケンスの型"));
    return item;
}

std::optional<Advice> checkDefault(const CallExpression &call, const SubroutineSymbol &method,
                                   const ClassType &owner, const Report &report) {
    auto pkg = owner.getParentScope();
    auto params = method.getArguments();
    if (!owner.genericClass || method.name != "set" ||
        method.subroutineKind != SubroutineKind::Function ||
        !method.flags.has(MethodFlags::Static) || !method.getReturnType().isVoid() ||
        params.size() != 4 || call.arguments().size() != 4 || !params[1]->getType().isString() ||
        !params[2]->getType().isString() ||
        !libraryType(params[3]->getType(), pkg, "uvm_object_wrapper"))
        return {};
    auto key = call.arguments()[2]->unwrapImplicitConversions().as_if<StringLiteral>();
    auto get = call.arguments()[3]->unwrapImplicitConversions().as_if<CallExpression>();
    if (!key || key->getValue() != "default_sequence" || !get || get->isSystemCall())
        return {};
    auto getter = std::get<const SubroutineSymbol *>(get->subroutine);
    if (!getter || getter->name != "get_type" || !getter->flags.has(MethodFlags::Static) ||
        !getter->getArguments().empty())
        return {};

    // Standard registration macros return type_id, an alias for
    // uvm_object_registry#(T, ...). A wrapper alone cannot identify T.
    auto registry = getter->getReturnType().getCanonicalType().as_if<ClassType>();
    if (!registry || !libraryType(*registry, pkg, "uvm_object_registry") ||
        registry->genericParameters.empty())
        return {};
    auto type = registry->genericParameters.front()->as_if<TypeParameterSymbol>();
    auto cls = type ? type->targetType.getType().getCanonicalType().as_if<ClassType>() : nullptr;
    if (!cls || !extends(*cls, pkg, "uvm_object") || extends(*cls, pkg, "uvm_sequence_base"))
        return {};
    auto span = invocationRange(*get);
    return Advice{
        "KL-UVM-007",
        span.start(),
        report.local("The default_sequence wrapper registers ", "default_sequence の登録型 ") +
            std::string(cls->name) +
            report.local(", which does not extend uvm_sequence_base. Check the sequence type and "
                         "any factory overrides.",
                         " は uvm_sequence_base "
                         "を継承していません。シーケンスの型とファクトリのオーバーライドを確認して"
                         "ください。"),
        {{"package", "uvm_pkg"},
         {"class", owner.name},
         {"method", method.name},
         {"field", key->getValue()},
         {"registeredType", cls->name}},
        {{cls->location, report.local("registered type", "登録型の宣言")},
         {key->sourceRange.start(), report.local("configuration field", "設定フィールド")}},
        span.end()};
}
} // namespace

// The library's `uvm_do and `uvm_send accept an item or a sequence. They call
// start_item only after is_item() or a failed cast to uvm_sequence_base.
void addProvenItems(const Expression &condition, bool branch,
                    std::vector<const Expression *> &items) {
    auto &expr = condition.unwrapImplicitConversions();
    if (auto unary = expr.as_if<UnaryExpression>();
        unary && unary->op == UnaryOperator::LogicalNot) {
        addProvenItems(unary->operand(), !branch, items);
        return;
    }
    if (auto binary = expr.as_if<BinaryExpression>()) {
        // Both operands of a true && are true, and both operands of a false || are false.
        if (binary->op == (branch ? BinaryOperator::LogicalAnd : BinaryOperator::LogicalOr)) {
            addProvenItems(binary->left(), branch, items);
            addProvenItems(binary->right(), branch, items);
        }
        return;
    }
    auto call = expr.as_if<CallExpression>();
    if (!call)
        return;
    auto library = [](const Scope *pkg) {
        auto symbol = pkg ? &pkg->asSymbol() : nullptr;
        return symbol && symbol->kind == SymbolKind::Package && symbol->name == "uvm_pkg";
    };
    if (!call->isSystemCall()) {
        auto method = std::get<const SubroutineSymbol *>(call->subroutine);
        auto owner = method->getParentScope();
        auto cls = owner ? owner->asSymbol().as_if<ClassType>() : nullptr;
        if (branch && method->name == "is_item" && cls && library(cls->getParentScope()) &&
            call->thisClass())
            items.push_back(call->thisClass());
        return;
    }
    if (branch || call->getSubroutineName() != "$cast" || call->arguments().size() != 2)
        return;
    // A failed cast to a derived type does not exclude other sequences.
    auto target = call->arguments()[0]->type->getCanonicalType().as_if<ClassType>();
    if (target && target->name == "uvm_sequence_base" && library(target->getParentScope()))
        items.push_back(&call->arguments()[1]->unwrapImplicitConversions());
}

std::optional<Advice> inspectUvmSequences(const CallExpression &call,
                                          const SubroutineSymbol &method, const ClassType &owner,
                                          const Report &report) {
    if (owner.name == "uvm_sequence_base" && report.opts.enabled("KL-UVM-006"))
        return checkItem(call, method, owner, report);
    if (owner.name == "uvm_config_db" && report.opts.enabled("KL-UVM-007"))
        return checkDefault(call, method, owner, report);
    return {};
}
} // namespace kl
