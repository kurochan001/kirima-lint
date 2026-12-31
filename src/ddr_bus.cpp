// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "ddr.h"
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Keep the instance prefix, accept common channel spellings (AWVALID,
// aw_valid, s_axi_awvalid). Names select candidates, binding checks the ports.
std::string lower(std::string_view name) {
    std::string result(name);
    for (auto &c : result) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return result;
}

std::optional<std::string> channel(std::string_view name, std::string_view suffix) {
    auto key = lower(name);
    if (!key.ends_with(suffix))
        return {};
    key.resize(key.size() - suffix.size());
    if (key.ends_with('_'))
        key.pop_back();
    const auto tail = key.substr(key.find_last_of('_') + 1);
    if (tail == "ar" || tail == "aw" || tail == "w" || tail == "r" || tail == "b")
        return key;
    return {};
}

const Symbol *netOrVar(const Expression &expr) {
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isSimpleBitVector())
        return nullptr;
    auto s = expr.getSymbolReference();
    return s && (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net) ? s : nullptr;
}

const PortSymbol *portOf(const InstanceBodySymbol &body, const Symbol &signal,
                         ArgumentDirection direction) {
    for (auto sym : body.getPortList()) {
        auto port = sym->as_if<PortSymbol>();
        if (port && port->internalSymbol == &signal && port->direction == direction)
            return port;
    }
    return nullptr;
}

const Expression *bypass(const Expression &expr, const InstanceBodySymbol &body,
                         const std::string &prefix) {
    const auto &e = expr.unwrapImplicitConversions();
    if (auto op = e.as_if<BinaryExpression>(); op && op->op == BinaryOperator::LogicalOr) {
        if (auto left = bypass(op->left(), body, prefix))
            return left;
        return bypass(op->right(), body, prefix);
    }
    auto neg = e.as_if<UnaryExpression>();
    if (!neg || neg->op != UnaryOperator::LogicalNot)
        return nullptr;
    const auto &input = neg->operand().unwrapImplicitConversions();
    auto valid = netOrVar(input);
    if (!valid || input.type->getBitWidth() != 1)
        return nullptr;
    auto port = portOf(body, *valid, ArgumentDirection::In);
    return port && channel(port->name, "valid") == prefix ? &e : nullptr;
}

AdviceList forced(const Expression &data, const Expression &mask, const Report &report) {
    auto strobe = netOrVar(data);
    auto rep = mask.as_if<ReplicationExpression>();
    if (!strobe || !rep || !strobe->getParentScope())
        return {};
    auto body = strobe->getParentScope()->asSymbol().as_if<InstanceBodySymbol>();
    if (!body)
        return {};
    auto port = portOf(*body, *strobe, ArgumentDirection::In);
    auto prefix = port ? channel(port->name, "strb") : std::nullopt;
    if (!prefix || (*prefix != "w" && !prefix->ends_with("_w")))
        return {};
    auto width = data.type->getBitWidth();
    if (width < 2 || !rep->type->isSimpleBitVector() || rep->type->getBitWidth() != width)
        return {};
    auto concat = rep->concat().as_if<ConcatenationExpression>();
    if (!concat || concat->operands().size() != 1)
        return {};
    const auto &control = *concat->operands().front();
    auto last = netOrVar(control);
    if (!last || last->getParentScope() != body || control.type->getBitWidth() != 1 ||
        channel(last->name, "last") != prefix)
        return {};
    return {{"KL-RTL-044",
             mask.sourceRange.start(),
             report.local("OR with the replicated last-beat flag sets every strobe bit. Check "
                          "partial and zero-byte writes on the last beat.",
                          "最終ビート信号を複製して OR を取ると、最終ビートで全ストローブが "
                          "1 になります。部分書き込みと全バイト無効の動作を確認してください。"),
             {{"strobe", port->name}, {"last", last->name}, {"width", width}},
             {{data.sourceRange.start(), report.local("original strobes", "元のストローブ")},
              {last->location, report.local("last-beat flag", "最終ビート信号")}},
             mask.sourceRange.end()}};
}
} // namespace

AdviceList inspectHandshake(const InstanceBodySymbol &body, const Report &report) {
    AdviceList result;
    for (auto &assign : body.membersOfType<ContinuousAssignSymbol>()) {
        auto expr = assign.getAssignment().as_if<AssignmentExpression>();
        if (!expr || assign.getDelay())
            continue;
        auto ready = netOrVar(expr->left());
        if (!ready || expr->left().type->getBitWidth() != 1)
            continue;
        auto port = portOf(body, *ready, ArgumentDirection::Out);
        auto prefix = port ? channel(port->name, "ready") : std::nullopt;
        if (!prefix)
            continue;
        auto term = bypass(expr->right(), body, *prefix);
        if (!term)
            continue;
        auto valid =
            term->as<UnaryExpression>().operand().unwrapImplicitConversions().getSymbolReference();
        result.push_back(
            {"KL-RTL-043",
             term->sourceRange.start(),
             report.local(
                 "This assignment drives READY high whenever VALID is low. Check whether this "
                 "bypasses "
                 "an address or capacity requirement while idle.",
                 "この代入は VALID が 0 の間、READY に 1 を出力します。アドレス受理や空き容量の"
                 "条件を待機中も満たす必要があるか確認してください。"),
             {{"ready", port->name}, {"valid", valid->name}, {"channel", *prefix}},
             {{expr->left().sourceRange.start(), report.local("READY output", "READY 出力")},
              {valid->location, report.local("VALID input", "VALID 入力")}},
             term->sourceRange.end()});
    }
    return result;
}

AdviceList inspectStrobe(const BinaryExpression &expr, const Report &report) {
    if (expr.op != BinaryOperator::BinaryOr)
        return {};
    const auto &a = expr.left().unwrapImplicitConversions();
    const auto &b = expr.right().unwrapImplicitConversions();
    return a.kind == ExpressionKind::Replication ? forced(b, a, report) : forced(a, b, report);
}
} // namespace kl
