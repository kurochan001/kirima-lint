// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Limit tracking to named variables in one straight-line statement list.
// An earlier use may supply a fallback, including via another output argument.
struct References : ASTVisitor<References, VisitFlags::Expressions> {
    std::set<const Symbol *> seen;
    void handle(const NamedValueExpression &expr) { seen.insert(&expr.symbol); }
};

const Expression &pathReference(const Expression &arg) {
    const Expression *expr = &arg.unwrapImplicitConversions();
    if (auto a = expr->as_if<AssignmentExpression>(); a && a->isLValueArg())
        expr = &a->left();
    return *expr;
}

const VariableSymbol *pathVariable(const Expression &arg) {
    auto expr = &pathReference(arg);
    if (expr->kind != ExpressionKind::NamedValue ||
        (!expr->type->isString() && !expr->type->isIntegral()))
        return nullptr;
    auto s = expr->getSymbolReference();
    if (!s || s->kind != SymbolKind::Variable)
        return nullptr;
    return &s->as<VariableSymbol>();
}

void fileInput(const CallExpression &read, const VariableSymbol &path, const CallExpression &use,
               const Report &report, AdviceList &result) {
    auto range = invocationRange(read);
    result.push_back(
        {"KL-TB-019",
         range.start(),
         report.local("The result of $value$plusargs is discarded before using this file name. "
                      "Check that the argument was supplied or provide a default path.",
                      "$value$plusargs の成否を確認せずにファイル名を使っています。"
                      "引数が指定されたことを確認するか、既定のパスを用意してください。"),
         {{"variable", path.name}, {"consumer", use.getSubroutineName()}},
         {{use.sourceRange.start(), report.local("file name used here", "ファイル名の使用箇所")}},
         range.end()});
}
} // namespace

AdviceList inspectRunControl(const StatementList &list, const Report &report,
                             const FirstUses &firstUses) {
    const bool fileCheck = report.opts.enabled("KL-TB-019");
    const bool finishCheck = report.opts.enabled("KL-TB-020");
    const CallExpression *error = nullptr;
    std::map<const Symbol *, const CallExpression *> pending;
    AdviceList result;
    for (auto stmt : list.list) {
        auto line = stmt->as_if<ExpressionStatement>();
        auto decl = stmt->as_if<VariableDeclStatement>();
        auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
        if (!expr) {
            pending.clear();
            error = nullptr;
            continue;
        }
        auto rhs = expr;
        auto assign = expr->as_if<AssignmentExpression>();
        if (assign && assign->isBlocking() && !assign->timingControl && !assign->isCompound())
            rhs = &assign->right();
        auto call = rhs->unwrapImplicitConversions().as_if<CallExpression>();
        if (call && !call->isSystemCall())
            call = nullptr;
        auto name = call ? call->getSubroutineName() : std::string_view{};
        if (finishCheck && error && name == "$finish") {
            auto range = invocationRange(*call);
            result.push_back(
                {"KL-TB-020",
                 range.start(),
                 report.local(
                     "$finish immediately follows $error. A runner that relies only on "
                     "the exit code may report a pass. Check its error policy.",
                     "$error の直後に $finish しています。終了値だけで判定すると"
                     "合格になる環境があります。実行時のエラー判定方法を確認してください。"),
                 {{"report", "$error"}, {"termination", "$finish"}},
                 {{error->sourceRange.start(), report.local("error report", "エラー報告")}},
                 range.end()});
        }
        error = name == "$error" ? call : nullptr;
        if (!fileCheck)
            continue;

        if (call && (name == "$readmemh" || name == "$readmemb" || name == "$fopen") &&
            !call->arguments().empty()) {
            if (auto path = pathVariable(*call->arguments().front())) {
                auto it = pending.find(path);
                if (it != pending.end())
                    fileInput(*it->second, *path, *call, report, result);
            }
        }
        const VariableSymbol *candidate = nullptr;
        if (line && !assign && name == "$value$plusargs" && call->arguments().size() == 2) {
            auto path = pathVariable(*call->arguments()[1]);
            auto first = firstUses.find(path);
            if (path && !path->getInitializer() && first != firstUses.end() &&
                first->second == &pathReference(*call->arguments()[1]))
                candidate = path;
        }
        References current;
        expr->visit(current);
        for (auto symbol : current.seen)
            pending.erase(symbol);
        if (candidate)
            pending[candidate] = call;
    }
    return result;
}
} // namespace kl
