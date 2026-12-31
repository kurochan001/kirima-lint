// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "uvm_contracts.h"
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
bool inUvm(const ClassType &type) {
    auto scope = type.getParentScope();
    return scope && scope->asSymbol().kind == SymbolKind::Package &&
           scope->asSymbol().name == "uvm_pkg";
}

std::optional<Advice> inspectTarget(const CallExpression &call, const SubroutineSymbol &method,
                                    const ClassType &owner, const Report &report) {
    if (!report.opts.enabled("KL-UVM-008") || !owner.genericClass || method.name != "connect" ||
        method.subroutineKind != SubroutineKind::Function || !method.getReturnType().isVoid() ||
        method.flags.has(MethodFlags::Static) || method.getArguments().size() != 1 ||
        !method.getArguments().front()->getType().isClass())
        return {};
    // IEEE 1800.2-2020 12.3.5.1.4 and 12.3.5.3.4. Passthrough targets have
    // their own connect operations. Passing a target as the provider is legal.
    const bool blocking = owner.name == "uvm_tlm_b_target_socket";
    if (!blocking && owner.name != "uvm_tlm_nb_target_socket")
        return {};
    return Advice{
        "KL-UVM-008",
        call.sourceRange.start(),
        report.local("A terminating TLM-2 target socket cannot initiate connect(). "
                     "Check the connection direction and the socket types.",
                     "TLM-2 の終端ターゲットソケットから connect() は呼べません。"
                     "接続の向きとソケットの型を確認してください。"),
        {{"package", "uvm_pkg"},
         {"class", owner.name},
         {"method", method.name},
         {"blocking", blocking}},
        {{method.location, report.local("target socket method", "終端ソケットのメソッド")}},
        invocationRange(call).end()};
}
} // namespace

std::optional<Advice> inspectUvmCall(const CallExpression &call, const Report &report) {
    if (call.isSystemCall())
        return {};
    const auto *method = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!method || !method->getParentScope())
        return {};
    const auto *owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    if (!owner || !inUvm(*owner))
        return {};
    if (owner->name == "uvm_field_op" || owner->name == "uvm_packer")
        return inspectUvmValues(call, *method, *owner, report);
    if (owner->name == "uvm_sequence_base" || owner->name == "uvm_config_db")
        return inspectUvmSequences(call, *method, *owner, report);
    return inspectTarget(call, *method, *owner, report);
}

std::optional<Advice> inspectUvmConstruction(const NewClassExpression &expr, const Report &report) {
    // Some libraries declare this IEEE 1800.2-2020 E.8.1 virtual class concrete.
    // If the front end already rejects it, leave the error to the compiler.
    const auto *type = expr.type->getCanonicalType().as_if<ClassType>();
    if (!type || type->name != "uvm_reg_mem_built_in_seq" || type->isAbstract ||
        type->genericClass || expr.isSuperClass || !inUvm(*type))
        return {};
    const auto *base = type->getBaseClass();
    const auto *reg = base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
    if (!reg || reg->name != "uvm_reg_sequence" || !reg->genericClass || !inUvm(*reg))
        return {};
    return Advice{"KL-UVM-009",
                  expr.sourceRange.start(),
                  report.local("IEEE 1800.2 defines uvm_reg_mem_built_in_seq as virtual. "
                               "Construct a concrete subclass for portability.",
                               "IEEE 1800.2 では uvm_reg_mem_built_in_seq は仮想クラスです。"
                               "移植性のために具象派生クラスを生成してください。"),
                  {{"package", "uvm_pkg"}, {"class", type->name}, {"standardVirtual", true}},
                  {{type->location, report.local("library declaration", "ライブラリ側の宣言")}},
                  expr.sourceRange.end()};
}
} // namespace kl
