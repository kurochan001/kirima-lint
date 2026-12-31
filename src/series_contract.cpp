// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/Compilation.h>
#include <slang/ast/expressions/AssertionExpr.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *signal(const Expression &expr) {
    auto &e = expr.unwrapImplicitConversions();
    if (e.kind != ExpressionKind::NamedValue || !e.type->isSimpleBitVector() ||
        e.type->getBitWidth() != 1)
        return nullptr;
    auto sym = e.getSymbolReference();
    return sym && (sym->kind == SymbolKind::Net || sym->kind == SymbolKind::Variable) ? sym
                                                                                      : nullptr;
}

const PortSymbol *portFor(const InstanceBodySymbol &body, const Symbol *symbol,
                          ArgumentDirection direction) {
    if (!symbol)
        return nullptr;
    for (auto member : body.getPortList()) {
        auto port = member->as_if<PortSymbol>();
        if (port && port->internalSymbol == symbol && port->direction == direction)
            return port;
    }
    return nullptr;
}

// A one-hop wire alias is common with .* connections. Variable declaration
// initializers, gated requests and delayed assignments are not direct aliases.
const PortSymbol *forwardedInput(const InstanceBodySymbol &parent, const Expression &actual) {
    auto local = signal(actual);
    if (!local || local->getParentScope() != &parent)
        return nullptr;
    if (auto input = portFor(parent, local, ArgumentDirection::In))
        return input;
    const Expression *driver = nullptr;
    if (auto net = local->as_if<NetSymbol>()) {
        if (net->getDelay())
            return nullptr;
        driver = net->getInitializer();
    }
    for (auto &continuous : parent.membersOfType<ContinuousAssignSymbol>()) {
        auto assign = continuous.getAssignment().as_if<AssignmentExpression>();
        if (!assign || signal(assign->left()) != local)
            continue;
        if (driver || continuous.getDelay())
            return nullptr;
        driver = &assign->right();
    }
    return driver ? portFor(parent, signal(*driver), ArgumentDirection::In) : nullptr;
}

const Expression *term(const AssertionExpr &expr) {
    auto simple = expr.as_if<SimpleAssertionExpr>();
    if (!simple || simple->repetition)
        return nullptr;
    auto &value = simple->expr.unwrapImplicitConversions();
    auto neg = value.as_if<UnaryExpression>();
    if (neg && neg->op == UnaryOperator::LogicalNot)
        return &neg->operand().unwrapImplicitConversions();
    return &value;
}
} // namespace

AdviceList inspectChildAssumptions(const InstanceSymbol &instance, const Report &report) {
    if (!instance.isModule() || !instance.getParentScope() || !instance.arrayPath.empty())
        return {};
    auto parent = instance.getParentScope()->asSymbol().as_if<InstanceBodySymbol>();
    const auto &child = instance.getCanonicalBody() ? *instance.getCanonicalBody() : instance.body;
    if (!parent || child.getCompilation().getDefaultDisable(child))
        return {};
    AdviceList result;
    for (auto &proc : child.membersOfType<ProceduralBlockSymbol>()) {
        if (!proc.isFromAssertion)
            continue;
        auto stmt = sequenceBody(proc.getBody()).as_if<ConcurrentAssertionStatement>();
        if (!stmt || stmt->assertionKind != AssertionKind::Assume)
            continue;
        auto spec = stmt->propertySpec.as_if<ClockingAssertionExpr>();
        auto event = spec ? spec->clocking.as_if<SignalEventControl>() : nullptr;
        if (!event || event->iffCondition ||
            (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
            continue;
        auto imp = spec->expr.as_if<BinaryAssertionExpr>();
        if (!imp || imp->op != BinaryAssertionOperator::OverlappedImplication)
            continue;
        auto request = term(imp->left);
        auto status = term(imp->right);
        if (!request || !status || signal(*request) == signal(event->expr))
            continue;
        auto input = portFor(child, signal(*request), ArgumentDirection::In);
        auto output = portFor(child, signal(*status), ArgumentDirection::Out);
        if (!input || !output)
            continue;

        // Ports of a reused canonical body and the instance's own port symbols
        // may be different objects. Use the bound input port's external name.
        for (auto conn : instance.getPortConnections()) {
            if (conn->port.name != input->name)
                continue;
            auto actual = conn->getExpression();
            auto origin = actual ? forwardedInput(*parent, *actual) : nullptr;
            if (!origin)
                continue;
            auto site = request->sourceRange;
            result.push_back(
                {"KL-SVA-015",
                 site.start(),
                 report.local("A child assumption constrains a forwarded parent input using a "
                              "child output. Check the assumption as an assertion at the parent "
                              "boundary so an illegal request cannot disappear from the search.",
                              "子の出力を条件とする前提が、親から直結した入力を制限します。"
                              "不正な要求を探索から除外しないよう、親側でこの前提が成立するか"
                              "アサーションとして確認してください。"),
                 {{"parentInput", origin->name},
                  {"childInput", input->name},
                  {"childOutput", output->name},
                  {"instance", instance.name}},
                 {{status->sourceRange.start(), report.local("required output", "条件となる出力")},
                  {instance.location, report.local("child instance", "子インスタンス")},
                  {origin->location, report.local("forwarded input", "直結された親の入力")}},
                 site.end()});
        }
    }
    return result;
}
} // namespace kl
