// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "uvm_contracts.h"
#include <set>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Evaluate the bound argument, including its conversion to the formal type.
// Skip X/Z inputs even when a conversion to bit or int would erase them.
std::optional<SVInt> constantArgument(const Expression &arg, const SubroutineSymbol &method) {
    EvalContext ctx(method);
    const auto &raw = arg.unwrapImplicitConversions();
    if (!raw.type->isIntegral())
        return {};
    if (raw.type->isFourState() && !arg.type->isFourState()) {
        auto source = raw.eval(ctx);
        if (!source.isInteger() || source.hasUnknown())
            return {};
    }
    auto value = arg.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer();
}

std::optional<Advice> fieldOperations(const CallExpression &call, const SubroutineSymbol &method,
                                      const ClassType &owner, const Report &report) {
    auto params = method.getArguments();
    if (method.name != "set" || !method.getReturnType().isVoid() || params.size() != 3 ||
        !params[0]->getType().isIntegral() || !params[1]->getType().isClass() ||
        !params[2]->getType().isClass())
        return {};
    const auto &arg = *call.arguments().front();
    auto flags = constantArgument(arg, method);
    if (!flags)
        return {};

    // IEEE 1800.2-2020 5.7.2.2 counts reserved operations, not all set bits.
    // Resolve their values in uvm_pkg so aliases and user-defined bits work
    // without assuming a particular flag layout or a 64-bit mask.
    Strings operations;
    std::set<bitwidth_t> selected;
    std::string names;
    for (auto name : {"UVM_COPY", "UVM_COMPARE", "UVM_PRINT", "UVM_RECORD", "UVM_PACK",
                      "UVM_UNPACK", "UVM_SET"}) {
        auto symbol = owner.getParentScope()->find(name);
        auto param = symbol ? symbol->as_if<ParameterSymbol>() : nullptr;
        if (!param)
            continue;
        const auto &mask = param->getValue();
        if (!mask.isInteger() || mask.hasUnknown() || mask.integer().countOnes() != 1)
            continue;
        auto bit = mask.integer().getActiveBits() - 1;
        if (bit >= flags->getBitWidth() || !bool((*flags)[int32_t(bit)]) ||
            !selected.insert(bit).second)
            continue;
        if (!names.empty())
            names += " | ";
        names += name;
        operations.emplace_back(name);
    }
    if (operations.size() < 2)
        return {};
    auto message = report.local("uvm_field_op::set selects multiple operations (",
                                "uvm_field_op::set で複数の操作を指定しています（") +
                   names +
                   report.local("). Select one reserved operation per call.",
                                "）。1 回の呼び出しで指定する予約操作は一つにしてください。");
    return Advice{"KL-UVM-004",
                  arg.sourceRange.start(),
                  std::move(message),
                  {{"package", "uvm_pkg"},
                   {"class", owner.name},
                   {"method", method.name},
                   {"operations", operations}},
                  {{method.location, report.local("resolved method", "解決先のメソッド")}},
                  arg.sourceRange.end()};
}

std::optional<Advice> packerWidth(const CallExpression &call, const SubroutineSymbol &method,
                                  const ClassType &owner, const Report &report) {
    const bool pack = method.name == "pack_field" || method.name == "pack_field_int";
    const bool unpack = method.name == "unpack_field" || method.name == "unpack_field_int";
    auto params = method.getArguments();
    if ((!pack && !unpack) || params.size() != (pack ? 2u : 1u) ||
        (pack && !method.getReturnType().isVoid()))
        return {};
    // The configured stream width is part of the library's type declarations.
    const auto &field = pack ? params.front()->getType() : method.getReturnType();
    const auto &sizeType = params.back()->getType();
    if (!field.isIntegral() || !sizeType.isIntegral() || !sizeType.isSigned() ||
        sizeType.getBitWidth() != 32)
        return {};
    const auto &arg = *call.arguments().back();
    auto size = constantArgument(arg, method);
    auto bits = size ? size->as<int32_t>() : std::nullopt;
    auto capacity = field.getBitWidth();
    if (!bits || *bits <= 0 || uint32_t(*bits) <= capacity)
        return {};
    auto message = std::string("uvm_packer::") + std::string(method.name) +
                   report.local(" requests ", " の指定幅 ") + std::to_string(*bits) +
                   (pack ? report.local(" bits, exceeding the input width of ",
                                        " ビットは入力幅を超えています。入力幅は ")
                         : report.local(" bits, exceeding the return width of ",
                                        " ビットは戻り値の幅を超えています。戻り値の幅は ")) +
                   std::to_string(capacity) +
                   report.local(" bits. Reduce the size or split the field.",
                                " ビットです。指定幅を減らすか、フィールドを分割してください。");
    return Advice{"KL-UVM-005",
                  arg.sourceRange.start(),
                  std::move(message),
                  {{"package", "uvm_pkg"},
                   {"class", owner.name},
                   {"method", method.name},
                   {"size", *bits},
                   {"capacity", capacity}},
                  {{pack ? params.front()->location : method.location,
                    pack ? report.local("value parameter", "値を渡す仮引数")
                         : report.local("return type declaration", "戻り値の型の宣言")}},
                  arg.sourceRange.end()};
}
} // namespace

std::optional<Advice> inspectUvmValues(const CallExpression &call, const SubroutineSymbol &method,
                                       const ClassType &owner, const Report &report) {
    if (method.subroutineKind != SubroutineKind::Function ||
        method.flags.has(MethodFlags::Static) ||
        call.arguments().size() != method.getArguments().size())
        return {};
    for (auto param : method.getArguments())
        if (param->direction != ArgumentDirection::In)
            return {};
    if (owner.name == "uvm_field_op" && report.opts.enabled("KL-UVM-004"))
        return fieldOperations(call, method, owner, report);
    if (owner.name == "uvm_packer" && report.opts.enabled("KL-UVM-005"))
        return packerWidth(call, method, owner, report);
    return {};
}
} // namespace kl
