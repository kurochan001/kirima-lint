// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/CoverSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *named(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    return value.kind == ExpressionKind::NamedValue ? value.getSymbolReference() : nullptr;
}

// An ordinary property of a separately declared covergroup type *is* copied.
// Embedded groups have their own anonymous type in the declaring class.
const CovergroupType *embedded(const Symbol &symbol) {
    auto field = symbol.as_if<ClassPropertySymbol>();
    auto group = field ? field->getType().getCanonicalType().as_if<CovergroupType>() : nullptr;
    return group && group->name.empty() && group->getParentScope() == field->getParentScope()
               ? group
               : nullptr;
}

// IEEE 1800-2023 8.12. Only inspect the immediately following, unconditional
// use. In particular, a null test and the static get_coverage method are safe.
void checkUse(const CallExpression &call, const Symbol &copy, SourceLocation origin,
              const Report &report, AdviceList &result) {
    if (call.isSystemCall() || !call.thisClass())
        return;
    auto group = call.thisClass()->unwrapImplicitConversions().as_if<MemberAccessExpression>();
    if (!group || named(group->value()) != &copy || !embedded(group->member))
        return;
    auto method = call.getSubroutineName();
    if (method != "sample" && method != "start" && method != "stop" &&
        method != "get_inst_coverage" && method != "set_inst_name")
        return;
    auto site = invocationRange(call);
    result.push_back(
        {"KL-COV-009",
         site.start(),
         report.local("A shallow copy leaves its embedded covergroup null. Construct a fresh "
                      "object to collect independent coverage or check the handle before use.",
                      "浅いコピーでは埋め込み covergroup が null になります。独立した測定用の"
                      "オブジェクトを新規生成するか、使用前にハンドルを確認してください。"),
         {{"object", copy.name}, {"covergroup", group->member.name}, {"method", method}},
         {{origin, report.local("shallow copy", "浅いコピー")}},
         site.end()});
}

const ClassPropertySymbol *ownField(const Expression &expr) {
    auto symbol = named(expr);
    if (auto member = expr.as_if<MemberAccessExpression>()) {
        auto base = named(member->value());
        if (base && base->name == "this")
            symbol = &member->member;
    }
    return symbol ? symbol->as_if<ClassPropertySymbol>() : nullptr;
}

struct BinRead {
    const ClassPropertySymbol &group;
    const CoverageBinSymbol &bin;
    SourceLocation construction;
    SourceLocation read;
};
using Pending = std::map<const ClassPropertySymbol *, BinRead>;

// IEEE 1800-2023 19.5. Collect bin definitions, not the sampled expression or
// an iff condition evaluated later. References are bound to class properties.
void rememberBins(const ClassPropertySymbol &field, const CovergroupType &group,
                  SourceLocation construction, Pending &pending) {
    for (auto &point : group.getBody().membersOfType<CoverpointSymbol>()) {
        for (auto &bin : point.membersOfType<CoverageBinSymbol>()) {
            auto record = [&](const Expression &e) {
                auto prop = ownField(e);
                if (prop && prop->flags.has(VariableFlags::Const) &&
                    prop->lifetime == VariableLifetime::Automatic &&
                    prop->getParentScope() == field.getParentScope() && !prop->getInitializer())
                    pending.try_emplace(prop,
                                        BinRead{field, bin, construction, e.sourceRange.start()});
            };
            auto visitor = makeVisitor([&](auto &, const NamedValueExpression &e) { record(e); },
                                       [&](auto &, const MemberAccessExpression &e) { record(e); });
            for (auto value : bin.getValues())
                value->visit(visitor);
            for (auto expr :
                 {bin.getNumberOfBinsExpr(), bin.getSetCoverageExpr(), bin.getWithExpr()})
                if (expr)
                    expr->visit(visitor);
            for (auto set : bin.getTransList())
                for (auto &range : set)
                    range.visitExprs(visitor);
        }
    }
}

void checkConstruction(const AssignmentExpression &assign, Pending &pending, const Report &report,
                       AdviceList &result) {
    auto field = ownField(assign.left());
    if (!field)
        return;
    auto &rhs = assign.right().unwrapImplicitConversions();
    if (rhs.kind == ExpressionKind::NewCovergroup) {
        if (auto group = embedded(*field))
            rememberBins(*field, *group, rhs.sourceRange.start(), pending);
        return;
    }
    auto it = pending.find(field);
    if (it == pending.end())
        return;
    auto &use = it->second;
    auto site = assign.left().sourceRange;
    result.push_back(
        {"KL-COV-010",
         site.start(),
         report.local("A bin already used this instance constant at covergroup construction. "
                      "Initialize the constant before constructing the covergroup.",
                      "このインスタンス定数は covergroup 生成時にビンの定義で使われています。"
                      "生成前に定数を初期化してください。"),
         {{"covergroup", use.group.name}, {"bin", use.bin.name}, {"constant", field->name}},
         {{use.construction, report.local("covergroup construction", "covergroup の生成")},
          {use.read, report.local("bin definition", "ビンの定義")}},
         site.end()});
    pending.erase(it);
}
} // namespace

AdviceList inspectSeriesCoverage(const StatementList &list, const Report &report) {
    AdviceList result;
    Pending pending;
    const bool copies = report.opts.enabled("KL-COV-009");
    const bool bins = report.opts.enabled("KL-COV-010");
    const Symbol *copy = nullptr;
    SourceLocation origin;
    for (auto stmt : list.list) {
        auto line = stmt->as_if<ExpressionStatement>();
        auto decl = stmt->as_if<VariableDeclStatement>();
        auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
        const Symbol *target = decl ? &decl->symbol : nullptr;
        if (expr) {
            if (auto assign = expr->as_if<AssignmentExpression>()) {
                if (assign->isBlocking() && !assign->isCompound() && !assign->timingControl) {
                    if (bins)
                        checkConstruction(*assign, pending, report, result);
                    target = named(assign->left());
                    expr = &assign->right();
                } else
                    expr = nullptr;
            }
        }
        if (!expr) {
            if (!decl)
                pending.clear();
            copy = nullptr;
            continue;
        }
        auto &value = expr->unwrapImplicitConversions();
        if (copy) {
            if (auto call = value.as_if<CallExpression>()) {
                checkUse(*call, *copy, origin, report, result);
                if (call->isSystemCall() && (call->getSubroutineName() == "$display" ||
                                             call->getSubroutineName() == "$write"))
                    for (auto arg : call->arguments())
                        if (auto c = arg->unwrapImplicitConversions().as_if<CallExpression>())
                            checkUse(*c, *copy, origin, report, result);
            }
            copy = nullptr;
        }
        if (copies && value.kind == ExpressionKind::CopyClass && target &&
            target->kind == SymbolKind::Variable) {
            copy = target;
            origin = value.sourceRange.start();
        }
    }
    return result;
}
} // namespace kl
