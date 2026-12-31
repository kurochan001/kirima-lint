// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "kirima_checks.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
bool inUvm(const Scope *scope) {
    return scope && scope->asSymbol().kind == SymbolKind::Package &&
           scope->asSymbol().name == "uvm_pkg";
}

bool isSet(const SubroutineSymbol &method) {
    auto owner = method.getParentScope()->asSymbol().as_if<ClassType>();
    auto args = method.getArguments();
    if (!owner || owner->name != "uvm_config_db" || !owner->genericClass ||
        !inUvm(owner->getParentScope()) || !method.flags.has(MethodFlags::Static) ||
        !method.getReturnType().isVoid() || args.size() != 4 || !args[1]->getType().isString() ||
        !args[2]->getType().isString())
        return false;
    auto component = args[0]->getType().getCanonicalType().as_if<ClassType>();
    return component && component->name == "uvm_component" &&
           component->getParentScope() == owner->getParentScope();
}

bool isMatch(const SubroutineSymbol &method) {
    auto args = method.getArguments();
    auto &type = method.getReturnType();
    return inUvm(method.getParentScope()) && type.isScalar() && !type.isFourState() &&
           args.size() == 2 && args[0]->getType().isString() && args[1]->getType().isString();
}

// Check the pattern only. The second argument to uvm_is_match is data.
// IEEE 1800.2-2020 C.4.2.2.1 permits expressions in both configuration names,
// but the official 2020.3.2 release matches the field name exactly.
void inspectPattern(AdviceList &result, const Expression &arg, const SubroutineSymbol &method,
                    std::string_view role, const Report &report) {
    EvalContext ctx(method);
    auto value = arg.eval(ctx);
    if (!value.isString())
        return;
    const auto &text = value.str();
    bool regex = text.size() > 2 && text.front() == '/' && text.back() == '/';
    auto range = arg.unwrapImplicitConversions().sourceRange;
    auto emit = [&](std::string id, std::string message, std::string_view marker) {
        result.push_back({std::move(id),
                          range.start(),
                          std::move(message),
                          {{"package", "uvm_pkg"},
                           {"method", method.name},
                           {"argument", role},
                           {"notation", regex ? "regex" : "glob"},
                           {"marker", marker}},
                          {{method.location, report.local("resolved function", "解決先の関数")}},
                          range.end()});
    };
    if (role == "field_name") {
        auto pos = text.find_first_of("*?+");
        if (regex || pos != std::string::npos)
            emit(
                "KL-UVM-010",
                report.local(
                    "Accellera UVM 2020.3.2 looks up field names exactly. Check whether "
                    "the library supports this field pattern or set each name separately.",
                    "Accellera UVM 2020.3.2 はフィールド名を完全一致で検索します。"
                    "使用するライブラリのパターン対応を確認するか、名前を個別に設定してください。"),
                regex ? "/" : text.substr(pos, 1));
        return;
    }

    // F.3.3.1: explicit regular expressions use different metacharacters.
    if (regex)
        return;
    auto special = text.find_first_of("^$|{}\\");
    if (special != std::string::npos && report.opts.enabled("KL-UVM-011"))
        emit("KL-UVM-011",
             report.local("This simplified pattern contains a literal that Accellera UVM "
                          "2020.3.2 can interpret as a regular expression character. "
                          "Check the intended matches and DPI configuration.",
                          "簡易パターンの文字を Accellera UVM 2020.3.2 が正規表現の記号として"
                          "扱う場合があります。意図した一致条件と DPI 設定を確認してください。"),
             text.substr(special, 1));
    if (text.find('+') != std::string::npos && report.opts.enabled("KL-UVM-012"))
        emit("KL-UVM-012",
             report.local("Accellera UVM 2020.3.2 without regex DPI treats + literally. "
                          "For one or more characters, consider ?*.",
                          "正規表現の DPI を使わない Accellera UVM 2020.3.2 では + が文字そのものに"
                          "一致します。1 文字以上に一致させるには ?* を検討してください。"),
             "+");
}
} // namespace

AdviceList inspectKirimaPatterns(const CallExpression &call, const Report &report) {
    if (call.isSystemCall())
        return {};
    auto method = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!method || !method->getParentScope() ||
        method->subroutineKind != SubroutineKind::Function ||
        call.arguments().size() != method->getArguments().size())
        return {};

    AdviceList result;
    const bool checkGlob = report.opts.enabled("KL-UVM-011") || report.opts.enabled("KL-UVM-012");
    auto args = call.arguments();
    if (method->name == "set" && isSet(*method)) {
        if (checkGlob)
            inspectPattern(result, *args[1], *method, "inst_name", report);
        if (report.opts.enabled("KL-UVM-010"))
            inspectPattern(result, *args[2], *method, "field_name", report);
    } else if (checkGlob && method->name == "uvm_is_match" && isMatch(*method))
        inspectPattern(result, *args[0], *method, "expr", report);
    return result;
}
} // namespace kl
