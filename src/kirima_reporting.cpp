// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "kirima_checks.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Reporting settings use two-state formals. Do not infer an intentional
// zero from an X/Z value that is erased by a conversion to bit or int.
bool knownZero(const Expression &arg, const SubroutineSymbol &method) {
    EvalContext ctx(method);
    const Expression *source = &arg;
    while (auto conversion = source->as_if<ConversionExpression>())
        source = &conversion->operand();
    if (!source->type->isIntegral())
        return false;
    if (source->type->isFourState()) {
        auto original = source->eval(ctx);
        if (!original.isInteger() || original.hasUnknown())
            return false;
    }
    auto value = arg.eval(ctx);
    return value.isInteger() && !value.hasUnknown() && !value.isTrue();
}
} // namespace

AdviceList inspectKirimaReporting(const CallExpression &call, const Report &report) {
    if (call.isSystemCall() || call.arguments().size() != 1)
        return {};
    auto method = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!method || !method->getParentScope())
        return {};
    const bool limit = method->name == "set_show_max";
    const bool enable = method->name == "set_response_queue_error_report_enabled";
    if (!limit && !enable && method->name != "set_response_queue_depth")
        return {};
    const char *id = limit ? "KL-UVM-013" : enable ? "KL-UVM-014" : "KL-UVM-015";
    if (!report.opts.enabled(id) || method->subroutineKind != SubroutineKind::Function ||
        method->flags.has(MethodFlags::Static) || !method->getReturnType().isVoid())
        return {};
    auto owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    if (!owner || owner->genericClass || !owner->getParentScope() ||
        owner->name != (limit ? "uvm_comparer" : "uvm_sequence_base"))
        return {};
    auto &pkg = owner->getParentScope()->asSymbol();
    auto params = method->getArguments();
    if (pkg.kind != SymbolKind::Package || pkg.name != "uvm_pkg" || params.size() != 1 ||
        params[0]->direction != ArgumentDirection::In)
        return {};

    // set_show_max(int unsigned), report_enabled(bit), queue_depth(int).
    auto &type = params[0]->getType();
    auto &arg = *call.arguments().front();
    if (!type.isSimpleBitVector() || type.isFourState() ||
        type.getBitWidth() != (enable ? 1u : 32u) || type.isSigned() != (!limit && !enable) ||
        !knownZero(arg, *method))
        return {};

    std::string message;
    if (limit)
        message = report.local(
            "set_show_max(0) hides field miscompare messages in Kirima UVM fix mode. "
            "Accellera UVM 2020.3.2 treats zero as unlimited. Check the comparison result.",
            "set_show_max(0) は Kirima UVM の修正モードでフィールドの不一致メッセージを抑止し、"
            "Accellera UVM 2020.3.2 では表示数を無制限にします。比較結果を確認してください。");
    else if (enable)
        message = report.local(
            "Response queue overflow reports are disabled. A full queue can drop a response "
            "without an error. Check how the sequence consumes responses.",
            "応答キューのオーバーフロー報告を無効にしています。満杯時にエラーを出さずに応答を"
            "破棄するため、シーケンスでの応答の受け取り方を確認してください。");
    else
        message =
            report.local("A response queue depth of zero prevents new responses from being queued. "
                         "Use -1 only if an unbounded queue is intended.",
                         "応答キューの深さが 0 の間は新しい応答を格納できません。"
                         "深さを無制限にしたい場合は -1 を指定してください。");
    auto site = arg.sourceRange;
    return {
        {id,
         site.start(),
         std::move(message),
         {{"package", pkg.name}, {"class", owner->name}, {"method", method->name}, {"value", 0}},
         {{method->location, report.local("resolved method", "解決先のメソッド")}},
         site.end()}};
}
} // namespace kl
