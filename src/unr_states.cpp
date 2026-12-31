// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "unr.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryOperator;

// Retain conversions when evaluating: a parameter can change width at a use.
std::optional<uint64_t> number(const Expression &expr, const VariableSymbol &var) {
    const auto &e = expr.unwrapImplicitConversions();
    if (e.kind == ExpressionKind::NamedValue) {
        auto s = e.getSymbolReference();
        if (!s || (s->kind != SymbolKind::Parameter && s->kind != SymbolKind::EnumValue))
            return {};
    } else if (e.kind != ExpressionKind::IntegerLiteral &&
               e.kind != ExpressionKind::UnbasedUnsizedIntegerLiteral)
        return {};
    if (!expr.type->isIntegral() || expr.type->getBitWidth() != var.getType().getBitWidth())
        return {};
    EvalContext ctx(var);
    auto value = expr.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    value.integer().setSigned(false);
    return value.integer().as<uint64_t>();
}

const VariableSymbol *named(const Expression &e) {
    if (e.kind != ExpressionKind::NamedValue || e.type->isSigned() ||
        !(e.type->isSimpleBitVector() || e.type->isEnum()) || e.type->getBitWidth() > 64 ||
        e.type->getBitWidth() < 2)
        return nullptr;
    auto s = e.getSymbolReference();
    return s ? s->as_if<VariableSymbol>() : nullptr;
}

const BinaryExpression *comparison(const ConditionalStatement &branch, Op op) {
    if (branch.conditions.size() != 1 || branch.conditions[0].pattern)
        return nullptr;
    auto cmp = branch.conditions[0].expr->as_if<BinaryExpression>();
    return cmp && cmp->op == op ? cmp : nullptr;
}

struct Test {
    SourceRange range;
    uint64_t value;
    const ConditionalStatement *branch;
};

struct State {
    bool selector = false;
    std::vector<Test> tests;
};

// Only direct clocked code. Do not use comparisons from another process,
// another instance, a loop body or a subroutine.
void findTests(const Statement &statement, std::map<const VariableSymbol *, State> &states) {
    auto &stmt = sequenceBody(statement);
    if (auto seq = stmt.as_if<StatementList>()) {
        for (auto item : seq->list)
            findTests(*item, states);
    } else if (auto cs = stmt.as_if<CaseStatement>()) {
        if (cs->condition != CaseStatementCondition::Normal)
            return;
        auto var = named(cs->expr);
        if (var)
            states[var].selector = true;
        for (auto &item : cs->items) {
            if (var && item.expressions.size() == 1) {
                const auto &label = *item.expressions.front();
                if (auto n = number(label, *var))
                    states[var].tests.push_back({label.sourceRange, *n, nullptr});
            }
            findTests(*item.stmt, states);
        }
        if (cs->defaultCase)
            findTests(*cs->defaultCase, states);
    } else if (auto branch = stmt.as_if<ConditionalStatement>()) {
        if (auto cmp = comparison(*branch, Op::Equality)) {
            if (auto var = named(cmp->left())) {
                if (auto n = number(cmp->right(), *var))
                    states[var].tests.push_back({cmp->sourceRange, *n, branch});
            }
        }
        findTests(branch->ifTrue, states);
        if (branch->ifFalse)
            findTests(*branch->ifFalse, states);
    }
}

// For c == limit / c > limit / c <= c + 1, the only nonconstant
// update is made below the limit. Every other write must stay in range.
const BinaryExpression *aboveLimit(const Test &test, const VariableSymbol &var,
                                   const AssignmentExpression &increment) {
    if (!test.branch || !test.branch->ifFalse)
        return nullptr;
    auto guard = sequenceBody(*test.branch->ifFalse).as_if<ConditionalStatement>();
    if (!guard || !guard->ifFalse)
        return nullptr;
    auto cmp = comparison(*guard, Op::GreaterThan);
    if (!cmp || named(cmp->left()) != &var || number(cmp->right(), var) != test.value)
        return nullptr;
    auto step = sequenceBody(*guard->ifFalse).as_if<ExpressionStatement>();
    if (!step || &step->expr != &increment)
        return nullptr;
    auto sum = increment.right().as_if<BinaryExpression>();
    if (!sum || sum->op != Op::Add || named(sum->left()) != &var || number(sum->right(), var) != 1)
        return nullptr;
    return cmp;
}

void inspect(AdviceList &result, const State &state, const VariableSymbol &var,
             const UnrWrites &writes, const Report &report) {
    auto initializer = var.getInitializer();
    auto initial = initializer ? number(*initializer, var) : std::nullopt;
    if (!initial)
        return;
    std::set<uint64_t> values{*initial};
    const AssignmentExpression *step = nullptr;
    for (auto update : writes.assignments.at(&var)) {
        if (!update->isNonBlocking())
            return;
        if (auto n = number(update->right(), var))
            values.insert(*n);
        else if (!step)
            step = update;
        else
            return;
    }
    for (const auto &test : state.tests) {
        if (state.selector && !step && report.opts.enabled("KL-RTL-037") &&
            !values.contains(test.value)) {
            result.push_back(
                {"KL-RTL-037",
                 test.range.start(),
                 report.local(
                     "Neither the initial value nor any constant update selects this state. "
                     "Review the transition table and recovery coverage.",
                     "この状態は初期値にも定数代入の値にもありません。"
                     "遷移表と異常状態からの復帰の測定方法を確認してください。"),
                 {{"selector", var.name},
                  {"value", test.value},
                  {"initial", *initial},
                  {"knownValues", values},
                  {"target", test.branch ? "if" : "case"}},
                 {{var.location, report.local("initialized state", "初期値のある状態変数")}},
                 test.range.end()});
        }
        if (step && report.opts.enabled("KL-RTL-038") && *values.rbegin() <= test.value) {
            if (auto guard = aboveLimit(test, var, *step)) {
                result.push_back(
                    {"KL-RTL-038",
                     guard->sourceRange.start(),
                     report.local(
                         "This counter increments only below the limit. Its initial value "
                         "and constant updates stay within the limit. Review the purpose "
                         "of the above-limit branch.",
                         "このカウンターは上限未満でだけ加算し、初期値と定数代入も上限以下です。"
                         "上限超過の分岐を測定する目的を確認してください。"),
                     {{"counter", var.name},
                      {"limit", test.value},
                      {"initial", *initial},
                      {"step", 1}},
                     {{test.range.start(), report.local("limit test", "上限の判定")},
                      {step->sourceRange.start(), report.local("unit increment", "1 ずつの加算")},
                      {var.location,
                       report.local("initialized counter", "初期値のあるカウンター")}},
                     guard->sourceRange.end()});
            }
        }
    }
}
} // namespace

CoverageFindings inspectUnrStates(const UnrWrites &writes, const Report &report,
                                  const analysis::AnalysisManager &manager) {
    CoverageFindings results;
    for (auto body : writes.bodies) {
        AdviceList findings;
        for (auto &block : body->membersOfType<ProceduralBlockSymbol>()) {
            if (block.procedureKind != ProceduralBlockKind::AlwaysFF)
                continue;
            auto timed = sequenceBody(block.getBody()).as_if<TimedStatement>();
            auto event = timed ? timed->timing.as_if<SignalEventControl>() : nullptr;
            if (!event || event->iffCondition || event->edge != EdgeKind::PosEdge ||
                event->expr.unwrapImplicitConversions().kind != ExpressionKind::NamedValue)
                continue;
            std::map<const VariableSymbol *, State> states;
            findTests(timed->stmt, states);
            for (auto &[var, state] : states) {
                if (!state.tests.empty() && writes.exclusive(*var, block, manager))
                    inspect(findings, state, *var, writes, report);
            }
        }
        if (!findings.empty())
            results.emplace(body, std::move(findings));
    }
    return results;
}
} // namespace kl
