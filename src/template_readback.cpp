// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "template_checks.h"
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/PortSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
bool bus(const Type &type, bitwidth_t width) {
    return width > 1 && type.isSimpleBitVector() && !type.isSigned() &&
           type.getBitWidth() == width && type.getFixedRange().isDescending() &&
           type.getFixedRange().right == 0;
}

const Symbol *signal(const Expression &value) {
    if (value.kind != ExpressionKind::NamedValue || !value.type->isSimpleBitVector())
        return nullptr;
    auto sym = value.getSymbolReference();
    return sym && (sym->kind == SymbolKind::Net || sym->kind == SymbolKind::Variable) ? sym
                                                                                      : nullptr;
}

bool zero(const Expression &expr, const Symbol &context) {
    EvalContext ctx(context);
    auto value = expr.eval(ctx);
    return value.isInteger() && !value.hasUnknown() && !value.isTrue();
}

const AssignmentExpression *write(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto a = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
    return a && !a->isNonBlocking() && !a->timingControl && !a->isCompound() ? a : nullptr;
}

bool fullWrite(const Expression &lhs, const Symbol &dest, bitwidth_t width) {
    if (signal(lhs) == &dest)
        return true;
    auto select = lhs.as_if<RangeSelectExpression>();
    return select && select->getSelectionKind() == RangeSelectionKind::Simple &&
           signal(select->value()) == &dest && select->type->getBitWidth() == width &&
           zero(select->right(), dest);
}
} // namespace

// Recognize a zero-default read mux with one independent selector per word.
// Partial fields elsewhere in the same register block do not establish peers.
AdviceList inspectReadback(const ProceduralBlockSymbol &block, const Report &report) {
    if (block.procedureKind != ProceduralBlockKind::AlwaysComb)
        return {};
    auto list = sequenceBody(block.getBody()).as_if<StatementList>();
    if (!list || list->list.size() < 4)
        return {};
    auto init = write(*list->list.front());
    auto dest = init ? signal(init->left()) : nullptr;
    if (!dest || !dest->getParentScope() || !zero(init->right(), *dest))
        return {};
    const auto width = init->left().type->getBitWidth();
    auto body = dest->getParentScope()->asSymbol().as_if<InstanceBodySymbol>();
    if (!body || !bus(*init->left().type, width))
        return {};
    std::set<const Symbol *> inputs, selectors, sources;
    for (auto sym : body->getPortList()) {
        auto port = sym->as_if<PortSymbol>();
        if (port && port->direction == ArgumentDirection::In && port->internalSymbol &&
            bus(port->getType(), width))
            inputs.insert(port->internalSymbol);
    }
    const Expression *mask = nullptr;
    const Symbol *source = nullptr;
    const Symbol *selector = nullptr;
    const Expression *peer = nullptr;
    bitwidth_t kept = 0;
    for (auto item : list->list) {
        auto branch = item->as_if<ConditionalStatement>();
        if (!branch || branch->ifFalse || branch->conditions.size() != 1 ||
            branch->conditions.front().pattern)
            continue;
        auto a = write(branch->ifTrue);
        if (!a || !fullWrite(a->left(), *dest, width))
            continue;
        auto &cond = branch->conditions.front().expr->unwrapImplicitConversions();
        auto gate = signal(cond);
        if (!gate || cond.type->getBitWidth() != 1 || !selectors.insert(gate).second)
            return {};
        auto &rhs = a->right().unwrapImplicitConversions();
        if (auto input = signal(rhs); input && inputs.contains(input)) {
            if (!sources.insert(input).second)
                return {};
            peer = &rhs;
            continue;
        }

        auto op = rhs.as_if<BinaryExpression>();
        if (mask || !op || op->op != BinaryOperator::BinaryAnd || rhs.type->getBitWidth() != width)
            return {};
        auto &left = op->left().unwrapImplicitConversions();
        auto &right = op->right().unwrapImplicitConversions();
        source = signal(left);
        mask = &right;
        if (!source) {
            source = signal(right);
            mask = &left;
        }
        if (!inputs.contains(source) || !sources.insert(source).second ||
            !mask->type->isIntegral() || mask->type->getBitWidth() != width)
            return {};
        EvalContext ctx(*dest);
        auto value = mask->eval(ctx);
        if (!value.isInteger() || value.hasUnknown())
            return {};
        kept = value.integer().getActiveBits();
        if (!kept || kept >= width || value.integer().countOnes() != kept)
            return {};
        selector = gate;
    }
    if (!mask || !peer || sources.size() < 3)
        return {};
    return {{"KL-RTL-048",
             mask->sourceRange.start(),
             report.local("Only this full-width input is masked down to its low bits on readback. "
                          "Check whether the high bits are reserved.",
                          "同じ幅の入力のうち、この読み出しだけが下位ビットに制限されています。"
                          "上位ビットが予約領域か確認してください。"),
             {{"source", source->name},
              {"selector", selector->name},
              {"destination", dest->name},
              {"width", width},
              {"keptWidth", kept},
              {"unmaskedPeers", sources.size() - 1}},
             {{source->location, report.local("input declaration", "入力の宣言")},
              {peer->sourceRange.start(), report.local("unmasked read", "マスクのない読み出し")}},
             mask->sourceRange.end()}};
}

// The input and original signal already have identical widths. Padding a
// genuinely narrower signal or extracting a different field is a separate use.
AdviceList inspectPaddedPort(const InstanceSymbol &symbol, const Report &report) {
    if (!symbol.isModule() || !symbol.arrayPath.empty())
        return {};
    AdviceList findings;
    for (auto connection : symbol.getPortConnections()) {
        auto port = connection->port.as_if<PortSymbol>();
        if (!port || port->direction != ArgumentDirection::In || port->name.empty())
            continue;
        auto expr = connection->getExpression();
        auto concat =
            expr ? expr->unwrapImplicitConversions().as_if<ConcatenationExpression>() : nullptr;
        if (!concat || concat->operands().size() != 2 || !concat->type->isIntegral())
            continue;
        auto width = concat->type->getBitWidth();
        if (!bus(port->getType(), width))
            continue;
        auto slice = concat->operands()[1]->as_if<RangeSelectExpression>();
        if (!slice || slice->getSelectionKind() != RangeSelectionKind::Simple ||
            !bus(*slice->value().type, width))
            continue;
        auto source = signal(slice->value());
        auto kept = slice->type->getBitWidth();
        if (!source || !kept || kept >= width || !zero(slice->right(), *source) ||
            !zero(*concat->operands().front(), *source))
            continue;
        auto site = concat->sourceRange;
        findings.push_back(
            {"KL-RTL-049",
             site.start(),
             report.local("The source and input port have the same width, but this connection "
                          "replaces the upper bits with zeros. Check the required input range.",
                          "信号と入力ポートが同じ幅ですが、この接続で上位ビットを 0 に置き換えて"
                          "います。入力に必要な値の範囲を確認してください。"),
             {{"source", source->name},
              {"port", port->name},
              {"width", width},
              {"keptWidth", kept}},
             {{source->location, report.local("source declaration", "信号の宣言")},
              {port->location, report.local("input port", "入力ポート")}},
             site.end()});
    }
    return findings;
}
} // namespace kl
