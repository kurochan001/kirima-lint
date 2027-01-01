// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "uvm_suite.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/types/AllTypes.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxFacts.h>
#include <slang/text/SourceManager.h>
#include <map>
#include <optional>
#include <set>

namespace kl {
using namespace slang;
using namespace slang::ast;
using namespace slang::syntax;

namespace {
bool inUvmPkg(const Symbol &symbol) {
    for (auto scope = symbol.getParentScope(); scope; scope = scope->asSymbol().getParentScope()) {
        auto &parent = scope->asSymbol();
        if (parent.kind == SymbolKind::Package)
            return parent.name == "uvm_pkg";
    }
    return false;
}

const ClassType *ownerClass(const Symbol &symbol) {
    auto scope = symbol.getParentScope();
    return scope ? scope->asSymbol().as_if<ClassType>() : nullptr;
}

const ClassType *parentClass(const ClassType &type) {
    auto base = type.getBaseClass();
    return base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
}

// A method declared in a class body, either with its body or as an extern prototype.
struct Method {
    const Symbol *decl;
    const SubroutineSymbol *body;
    std::string_view name;
    bitmask<MethodFlags> flags;
    Visibility visibility;
    bool isVirtual;
    const Symbol *overrides;
};

std::optional<Method> declaredMethod(const Symbol &member) {
    if (auto method = member.as_if<SubroutineSymbol>())
        return Method{method,
                      method,
                      method->name,
                      method->flags,
                      method->visibility,
                      method->isVirtual(),
                      method->getOverride()};
    if (auto proto = member.as_if<MethodPrototypeSymbol>())
        return Method{proto,         proto->getSubroutine(), proto->name,
                      proto->flags,  proto->visibility,      proto->isVirtual(),
                      proto->getOverride()};
    return {};
}

// Built-in class methods, and pre_randomize and post_randomize, which randomize
// calls in place of a virtual dispatch (IEEE 1800-2023 18.6.2).
bool implicit(const Method &method) {
    return method.flags.has(MethodFlags::BuiltIn | MethodFlags::Randomize |
                            MethodFlags::PrePostRandomize | MethodFlags::Static) ||
           method.name == "pre_randomize" || method.name == "post_randomize";
}

std::vector<Method> ownMethods(const ClassType &type) {
    std::vector<Method> result;
    for (auto &member : type.members()) {
        if (member.getParentScope() != &type)
            continue;
        if (auto method = declaredMethod(member); method && !implicit(*method) &&
                                                  !method->flags.has(MethodFlags::Constructor))
            result.push_back(*method);
    }
    return result;
}

const Symbol *nextOverride(const Symbol &symbol) {
    if (auto method = symbol.as_if<SubroutineSymbol>())
        return method->getOverride();
    if (auto proto = symbol.as_if<MethodPrototypeSymbol>())
        return proto->getOverride();
    return nullptr;
}

// Follow the override chain to a virtual method that a uvm_pkg class declares.
bool overridesLibrary(const Method &method, std::string_view cls) {
    for (auto base = method.overrides; base; base = nextOverride(*base)) {
        auto owner = ownerClass(*base);
        if (owner && owner->name == cls && base->name == method.name && inUvmPkg(*owner))
            return true;
    }
    return false;
}

std::string quoted(std::string_view cls, std::string_view method) {
    return std::string(cls) + "::" + std::string(method);
}

// IEEE 1800-2023 8.20. Only a virtual method is overridden. A method of the same
// name hides a non-virtual one, and a call through a base class handle keeps
// running the base version.
void inspectHidden(const ClassType &type, const Method &method, const Report &report,
                   AdviceList &result) {
    if (method.overrides)
        return;
    for (auto base = parentClass(type); base; base = parentClass(*base)) {
        std::optional<Method> hidden;
        for (auto &member : base->members())
            if (member.name == method.name && member.getParentScope() == base)
                hidden = declaredMethod(member);
        if (!hidden)
            continue;
        if (!inUvmPkg(*base) || hidden->isVirtual || hidden->visibility == Visibility::Local ||
            implicit(*hidden) || hidden->flags.has(MethodFlags::Constructor))
            return;
        result.push_back({"KL-UVM-025",
                          method.decl->location,
                          report.local("This method hides a non-virtual uvm_pkg method of the same "
                                       "name. A call through a base class handle still runs the "
                                       "library method.",
                                       "uvm_pkg の virtual でない同名メソッドを隠しています。"
                                       "基底クラスのハンドルから呼ぶと、ライブラリのメソッドが"
                                       "実行されます。"),
                          {{"class", type.name}, {"method", method.name}, {"base", base->name}},
                          {{hidden->decl->location,
                            report.local("non-virtual library method",
                                         "virtual でないライブラリのメソッド")}},
                          method.decl->location + method.name.size()});
        return;
    }
}

// Calls to uvm_report_error, including the expansion of `uvm_error. A call to a
// method of the same object outside uvm_pkg is followed into its body, and the
// error is attributed to that call.
struct ErrorReports : ASTVisitor<ErrorReports, VisitFlags::AllGood> {
    struct Site {
        const CallExpression *call;  // in the phase method
        const CallExpression *error; // the report itself
        std::string_view via;
    };
    std::vector<Site> sites;
    std::set<const SubroutineSymbol *> visited;
    const CallExpression *outer = nullptr;
    std::string_view via;

    // Walk only the arm that the front end has proved active.
    void handle(const ConditionalStatement &stmt) {
        const auto *value = stmt.conditions.size() == 1 && !stmt.conditions[0].pattern
                                ? stmt.conditions[0].expr->getConstant()
                                : nullptr;
        if (!value || !value->isInteger() || value->hasUnknown()) {
            visitDefault(stmt);
            return;
        }
        stmt.visitExprs(*this);
        if (value->isTrue())
            stmt.ifTrue.visit(*this);
        else if (stmt.ifFalse)
            stmt.ifFalse->visit(*this);
    }

    void handle(const CallExpression &call) {
        visitDefault(call);
        if (call.isSystemCall())
            return;
        auto method = std::get<const SubroutineSymbol *>(call.subroutine);
        if (!method)
            return;
        if (method->name == "uvm_report_error" && inUvmPkg(*method)) {
            if (!outer)
                sites.push_back({&call, &call, {}});
            else if (sites.empty() || sites.back().call != outer)
                sites.push_back({outer, &call, via});
            return;
        }
        // The base class version has its own finding.
        const bool super =
            call.syntax && call.syntax->getFirstToken().kind == parsing::TokenKind::SuperKeyword;
        auto self = !call.thisClass() || call.thisClass()->isThisHandle();
        if (!self || super || !ownerClass(*method) || inUvmPkg(*method) ||
            !visited.insert(method).second)
            return;
        auto savedOuter = outer;
        auto savedVia = via;
        if (!outer) {
            outer = &call;
            via = method->name;
        }
        method->getBody().visit(*this);
        outer = savedOuter;
        via = savedVia;
    }
};

// IEEE 1800.2-2020 F.7.3.6. The root checks the error count in its own
// end_of_elaboration_phase, which runs after the components below it.
void inspectElaborationErrors(const ClassType &type, const Method &method, const Report &report,
                              AdviceList &result) {
    if (method.name != "end_of_elaboration_phase" || !method.body ||
        !overridesLibrary(method, "uvm_component"))
        return;
    ErrorReports errors;
    errors.visited.insert(method.body);
    method.body->getBody().visit(errors);
    for (auto &found : errors.sites) {
        auto site = invocationRange(*found.call);
        Json evidence = {{"class", type.name}, {"phase", method.name}};
        std::vector<std::pair<SourceLocation, std::string>> related = {
            {method.decl->location, report.local("phase method", "フェーズのメソッド")}};
        if (!found.via.empty()) {
            evidence["via"] = found.via;
            related.emplace_back(found.error->sourceRange.start(),
                                 report.local("error report", "エラーの報告"));
        }
        result.push_back(
            {"KL-UVM-027",
             site.start(),
             report.local("This error is reported during end_of_elaboration_phase. IEEE "
                          "1800.2-2020 F.7.3.6 stops before start_of_simulation, but Accellera "
                          "2020.3.2 counts errors when the phase starts and continues. Report it "
                          "in an earlier phase or use a fatal message if the run must stop.",
                          "end_of_elaboration_phase の中でエラーを報告しています。IEEE "
                          "1800.2-2020 F.7.3.6 では start_of_simulation の前に停止しますが、"
                          "Accellera 2020.3.2 はフェーズ開始時にエラー数を数えるため、実行が"
                          "続きます。停止が必要なら、前のフェーズで報告するか致命的エラーに"
                          "してください。"),
             std::move(evidence),
             std::move(related),
             site.end()});
    }
}

void inspectOverride(const ClassType &type, const Method &method, const Report &report,
                     AdviceList &result) {
    const bool codec = method.name == "encode" || method.name == "decode";
    if (report.opts.enabled("KL-UVM-028") && codec && overridesLibrary(method, "uvm_reg_cbs")) {
        auto name = quoted("uvm_reg_cbs", method.name);
        result.push_back(
            {"KL-UVM-028",
             method.decl->location,
             report.local("This method overrides " + name +
                              ". Accellera 2020.3.2 passes a copy of the value array and discards "
                              "the result, so the change does not reach the backdoor access "
                              "(IEEE 1800.2-2020 18.11.2.7-8).",
                          name +
                              " を上書きしています。Accellera 2020.3.2 は値の配列のコピーを渡して"
                              "結果を捨てるため、変更はバックドアアクセスに反映されません"
                              "（IEEE 1800.2-2020 18.11.2.7–8）。"),
             {{"class", type.name}, {"method", method.name}},
             {},
             method.decl->location + method.name.size()});
    }
    if (report.opts.enabled("KL-UVM-030") && method.name == "pre_abort" &&
        overridesLibrary(method, "uvm_run_test_callback")) {
        result.push_back(
            {"KL-UVM-030",
             method.decl->location,
             report.local("IEEE 1800.2-2020 F.7.3.2 calls this callback after "
                          "uvm_component::pre_abort, but Accellera 2020.3.2 calls it first. "
                          "Check whether it reads state that a component sets in pre_abort.",
                          "IEEE 1800.2-2020 F.7.3.2 ではこのコールバックを "
                          "uvm_component::pre_abort の後に呼びますが、Accellera 2020.3.2 は先に"
                          "呼びます。コンポーネントが pre_abort で設定する状態を読んでいないか"
                          "確認してください。"),
             {{"class", type.name}, {"method", method.name}},
             {},
             method.decl->location + method.name.size()});
    }
}

// The receiver of a uvm_report_object method: a variable, or the object itself.
struct Receiver {
    const Symbol *variable = nullptr; // null for this
    std::string_view name = "this";
    auto operator<=>(const Receiver &other) const { return variable <=> other.variable; }
};

struct ReportCall {
    const CallExpression *call;
    std::string_view method;
    Receiver receiver;
};

std::optional<ReportCall> reportCall(const Statement &stmt) {
    auto expr = stmt.as_if<ExpressionStatement>();
    auto call = expr ? expr->expr.unwrapImplicitConversions().as_if<CallExpression>() : nullptr;
    if (!call || call->isSystemCall())
        return {};
    auto method = std::get<const SubroutineSymbol *>(call->subroutine);
    auto owner = method ? ownerClass(*method) : nullptr;
    if (!owner || owner->name != "uvm_report_object" || !inUvmPkg(*owner) ||
        method->flags.has(MethodFlags::Static))
        return {};
    Receiver receiver;
    if (auto object = call->thisClass()) {
        auto &value = object->unwrapImplicitConversions();
        if (!value.isThisHandle()) {
            auto var = value.kind == ExpressionKind::NamedValue ? value.getSymbolReference()
                                                                : nullptr;
            if (!var)
                return {};
            receiver = {var, var->name};
        }
    }
    return ReportCall{call, method->name, receiver};
}

const Symbol *assignedVariable(const Statement &stmt) {
    auto expr = stmt.as_if<ExpressionStatement>();
    auto assign = expr ? expr->expr.as_if<AssignmentExpression>() : nullptr;
    if (!assign)
        return nullptr;
    auto &left = assign->left().unwrapImplicitConversions();
    return left.kind == ExpressionKind::NamedValue ? left.getSymbolReference() : nullptr;
}
} // namespace

// IEEE 1800-2023 A.8.4 and A.8.5. A member select follows a hierarchical
// identifier, and a method call needs a method. Neither accepts a parenthesized
// expression followed by a property or field name.
AdviceList inspectParenMember(const MemberAccessExpression &expr, const Context &ctx) {
    auto syntax = expr.syntax ? expr.syntax->as_if<MemberAccessExpressionSyntax>() : nullptr;
    if (!syntax || syntax->left->kind != SyntaxKind::ParenthesizedExpression)
        return {};
    // Climb through selects of the same target to find an assignment.
    const SyntaxNode *node = syntax;
    auto parent = node->parent;
    while (parent && (parent->kind == SyntaxKind::ElementSelectExpression ||
                      parent->kind == SyntaxKind::MemberAccessExpression)) {
        node = parent;
        parent = parent->parent;
    }
    bool write = false;
    if (parent && SyntaxFacts::isAssignmentOperator(parent->kind))
        write = parent->as<BinaryExpressionSyntax>().left.get() == node;
    else if (parent && (parent->kind == SyntaxKind::PostincrementExpression ||
                        parent->kind == SyntaxKind::PostdecrementExpression ||
                        parent->kind == SyntaxKind::UnaryPreincrementExpression ||
                        parent->kind == SyntaxKind::UnaryPredecrementExpression))
        write = true;
    auto &report = ctx.report;
    // The bound expression starts inside the parentheses.
    auto site = syntax->sourceRange();
    Json evidence = {{"member", expr.member.name}, {"access", write ? "write" : "read"}};
    // Report each member once per macro invocation, naming the innermost macro.
    if (ctx.sm.isMacroLoc(site.start())) {
        if (auto name = ctx.sm.getMacroName(site.start()); !name.empty())
            evidence["macro"] = name;
        site = ctx.sm.getFullyExpandedRange(site);
    }
    return {{"KL-TB-054",
             site.start(),
             report.local("IEEE 1800-2023 has no syntax that selects a member of a parenthesized "
                          "expression (A.8.4, A.8.5), and another tool can reject it. Select the "
                          "member from the name without parentheses.",
                          "IEEE 1800-2023 には、括弧で囲んだ式からメンバーを選ぶ構文がありません"
                          "（A.8.4、A.8.5）。ほかのツールでは受け付けられない場合があります。"
                          "括弧を外し、名前から直接メンバーを選んでください。"),
             std::move(evidence),
             {},
             site.end()}};
}

AdviceList inspectSuiteClass(const ClassType &type, const Context &ctx) {
    auto &report = ctx.report;
    AdviceList result;
    for (auto &method : ownMethods(type)) {
        // A macro such as `uvm_sequence_library_utils declares its own methods by design.
        if (report.opts.enabled("KL-UVM-025") && !ctx.sm.isMacroLoc(method.decl->location))
            inspectHidden(type, method, report, result);
        if (report.opts.enabled("KL-UVM-027"))
            inspectElaborationErrors(type, method, report, result);
        inspectOverride(type, method, report, result);
    }
    return result;
}

// IEEE 1800.2-2020 6.3.8.3. The reset restores the handler's default settings.
// The settings per severity and ID stay in Accellera 2020.3.2.
AdviceList inspectSuiteReset(const StatementList &list, const Report &report) {
    AdviceList result;
    std::map<Receiver, ReportCall> settings;
    for (auto item : list.list) {
        if (auto var = assignedVariable(*item)) {
            settings.erase(Receiver{var, var->name});
            continue;
        }
        auto call = reportCall(*item);
        if (!call)
            continue;
        if (call->method == "set_report_severity_id_override" ||
            call->method == "set_report_severity_id_action" ||
            call->method == "set_report_severity_id_verbosity") {
            settings.try_emplace(call->receiver, *call);
            continue;
        }
        if (call->method != "reset_report_handler" || !call->call->arguments().empty())
            continue;
        auto found = settings.find(call->receiver);
        if (found == settings.end())
            continue;
        auto site = invocationRange(*call->call);
        result.push_back(
            {"KL-UVM-026",
             site.start(),
             report.local("reset_report_handler follows a setting per severity and ID on the same "
                          "object. IEEE 1800.2-2020 6.3.8.3 restores the defaults, but Accellera "
                          "2020.3.2 keeps these settings. Set them again if later reports depend "
                          "on the defaults.",
                          "同じオブジェクトで、重大度と ID ごとの設定の後に reset_report_handler "
                          "を呼んでいます。IEEE 1800.2-2020 6.3.8.3 では既定値に戻りますが、"
                          "Accellera 2020.3.2 はこの設定を保持します。後の報告が既定値に依存する"
                          "場合は、設定し直してください。"),
             {{"object", call->receiver.name}, {"setting", found->second.method}},
             {{found->second.call->sourceRange.start(),
               report.local("setting per severity and ID", "重大度と ID ごとの設定")}},
             site.end()});
        settings.erase(found);
    }
    return result;
}

// IEEE 1800.2-2020 18.12.2.1-2. Accellera 2020.3.2 declares the modes in
// uvm_mem_mam, but its default policy never reads mode or locality.
AdviceList inspectSuiteEnum(const NamedValueExpression &expr, const Report &report) {
    auto &symbol = expr.symbol;
    if (symbol.kind != SymbolKind::EnumValue || (symbol.name != "THRIFTY" && symbol.name != "NEARBY"))
        return {};
    const ClassType *owner = nullptr;
    for (auto scope = symbol.getParentScope(); scope && !owner;
         scope = scope->asSymbol().getParentScope())
        owner = scope->asSymbol().as_if<ClassType>();
    if (!owner || owner->name != "uvm_mem_mam" || !inUvmPkg(*owner))
        return {};
    return {{"KL-UVM-029",
             expr.sourceRange.start(),
             report.local("Accellera 2020.3.2 declares THRIFTY and NEARBY, but its default policy "
                          "never reads mode or locality (IEEE 1800.2-2020 18.12.2.1-2). Check the "
                          "allocated region without relying on this setting.",
                          "Accellera 2020.3.2 は THRIFTY と NEARBY を宣言していますが、既定の"
                          "ポリシーは mode と locality を参照しません（IEEE 1800.2-2020 "
                          "18.12.2.1–2）。この設定に頼らずに、割り当てた領域を確認してください。"),
             {{"value", symbol.name}, {"field", symbol.name == "THRIFTY" ? "mode" : "locality"}},
             {},
             expr.sourceRange.end()}};
}
} // namespace kl
