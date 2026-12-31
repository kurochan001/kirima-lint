// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/AllTypes.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

AdviceList inspectPortSwaps(const InstanceSymbol &instance, const Report &report) {
    if (!instance.isModule() || !instance.arrayPath.empty() || !instance.getSyntax())
        return {};
    auto decl = instance.getSyntax()->as_if<syntax::HierarchicalInstanceSyntax>();
    if (!decl || decl->connections.empty())
        return {};

    // Only a reciprocal pair of names is evidence of a possible transposition.
    // Unrelated signal names and explicit named-port remappings are intentional
    // enough that this check leaves them alone.
    struct Input {
        const PortSymbol &port;
        const Expression &expr;
        std::string_view name;
    };
    std::map<std::string_view, Input> inputs;
    AdviceList result;
    auto connections = instance.getPortConnections();
    if (connections.size() != instance.body.getPortList().size())
        return {}; // Expanded multiports do not have a one-to-one syntax mapping.
    for (size_t i = 0; i < connections.size() && i < decl->connections.size(); ++i) {
        if (decl->connections[i]->kind != syntax::SyntaxKind::OrderedPortConnection)
            continue;
        auto connection = connections[i];
        auto port = connection->port.as_if<PortSymbol>();
        if (!port || port->direction != ArgumentDirection::In || port->name.empty() ||
            !port->getType().isSimpleBitVector())
            continue;
        auto expr = connection->getExpression();
        if (!expr || expr->kind != ExpressionKind::NamedValue ||
            !expr->type->isMatching(port->getType()))
            continue;
        auto actual = expr->getSymbolReference();
        if (!actual || (actual->kind != SymbolKind::Net && actual->kind != SymbolKind::Variable) ||
            actual->name == port->name)
            continue;
        auto it = inputs.find(actual->name);
        inputs.emplace(port->name, Input{*port, *expr, actual->name});
        if (it == inputs.end() || it->second.name != port->name ||
            !it->second.port.getType().isMatching(port->getType()))
            continue;
        const auto &first = it->second;
        auto site = first.expr.sourceRange;
        result.push_back(
            {"KL-RTL-018",
             site.start(),
             report.local("Two positional inputs connect to signals named for each other's port. "
                          "Check the order or make the mapping explicit with named connections.",
                          "位置指定の入力 2 本が互いのポート名と同じ名前の信号につながっています。"
                          "接続順を確認し、意図した対応なら名前指定で明示してください。"),
             {{"firstPort", first.port.name},
              {"firstSignal", first.name},
              {"secondPort", port->name},
              {"secondSignal", actual->name},
              {"width", port->getType().getBitWidth()}},
             {{expr->sourceRange.start(), report.local("other connection", "もう一方の接続")},
              {first.port.location, report.local("first input port", "先の入力ポート")},
              {port->location, report.local("second input port", "後の入力ポート")}},
             site.end()});
    }
    return result;
}

AdviceList inspectPortKind(const PortSymbol &port, const Report &report) {
    if (!port.isAnsiPort || port.direction != ArgumentDirection::In || !port.internalSymbol)
        return {};
    auto decl = port.getSyntax();
    if (!decl || !decl->parent)
        return {};
    auto syntax = decl->parent->as_if<syntax::ImplicitAnsiPortSyntax>();
    if (!syntax)
        return {};
    // One finding per header. An inherited declarator has no direction token.
    auto header = syntax->header->as_if<syntax::VariablePortHeaderSyntax>();
    if (!header || !header->direction || header->varKeyword)
        return {};
    auto kind = port.isNetPort() ? "net" : "variable";
    return {{"KL-RTL-007",
             port.location,
             report.local("This input omits the port kind. The resolved kind is ",
                          "入力ポートの種別が省略されています。実効種別は ") +
                 kind +
                 report.local(". Check whether to specify wire or var.",
                              " です。wire または var を明記するか確認してください。"),
             {{"port", port.name}, {"effectiveKind", kind}, {"type", port.getType().toString()}},
             {{header->direction.location(), report.local("input declaration", "入力の宣言")}}}};
}

namespace {
AdviceList inspectOrder(const Expression &left, const Expression &right, const Report &report) {
    if (left.kind != ExpressionKind::NamedValue || right.kind != ExpressionKind::NamedValue ||
        !left.type->isSimpleBitVector() || !right.type->isSimpleBitVector() ||
        left.type->getBitWidth() != right.type->getBitWidth() || left.type->getBitWidth() < 2)
        return {};
    auto target = left.getSymbolReference();
    auto source = right.getSymbolReference();
    if (!target || !source)
        return {};
    auto to = left.type->getFixedRange(), from = right.type->getFixedRange();
    if ((from.left < from.right) == (to.left < to.right))
        return {};
    return {{"KL-RTL-008",
             right.sourceRange.start(),
             report.local("Packed range directions differ. Bits map by significance. "
                          "Check the indices at both ends.",
                          "packed 範囲の向きが異なります。ビットは桁の重みで対応します。"
                          "両端の添字を確認してください。"),
             {{"source", source->name},
              {"sourceRange", {from.left, from.right}},
              {"target", target->name},
              {"targetRange", {to.left, to.right}}},
             {{source->location, report.local("source declaration", "代入元の宣言")},
              {target->location, report.local("target declaration", "代入先の宣言")}}}};
}

AdviceList inspectFields(const Expression &left, const Expression &right, const Report &report) {
    auto type = left.type->getCanonicalType().as_if<PackedStructType>();
    auto concat = right.as_if<ConcatenationExpression>();
    if (!type || !concat || !concat->type->isIntegral() ||
        type->getBitWidth() != concat->type->getBitWidth())
        return {};
    auto args = concat->operands();
    Json parts = Json::array();
    const FieldSymbol *first = nullptr;
    size_t index = 0;
    for (const auto &field : type->membersOfType<FieldSymbol>()) {
        if (index >= args.size() || !args[index]->type->isIntegral())
            return {};
        auto actual = args[index++]->type->getBitWidth();
        auto expected = field.getType().getBitWidth();
        parts.push_back(
            {{"field", field.name}, {"fieldWidth", expected}, {"operandWidth", actual}});
        if (actual != expected && !first)
            first = &field;
    }
    if (!first || index != args.size())
        return {};
    return {
        {"KL-RTL-009",
         concat->sourceRange.start(),
         report.local(
             "The concatenation fits the packed struct but crosses a field boundary. "
             "Check the bit layout or use a named assignment pattern.",
             "連結全体の幅は packed 構造体に一致しますが、要素の区切りが"
             "フィールド境界と異なります。配置または名前付き代入パターンを確認してください。"),
         {{"width", type->getBitWidth()}, {"parts", std::move(parts)}},
         {{first->location, report.local("first differing field", "最初に幅が異なるフィールド")},
          {left.sourceRange.start(), report.local("assignment target", "代入先")}}}};
}
} // namespace

AdviceList inspectAssignment(const AssignmentExpression &expr, const Report &report) {
    if (expr.isCompound() || expr.isLValueArg())
        return {};
    const auto &right = expr.right().unwrapImplicitConversions();
    if (report.opts.enabled("KL-RTL-008") && right.kind == ExpressionKind::NamedValue)
        return inspectOrder(expr.left(), right, report);
    if (report.opts.enabled("KL-RTL-009"))
        return inspectFields(expr.left(), right, report);
    return {};
}

AdviceList inspectStream(const StreamingConcatenationExpression &expr, const Context &ctx) {
    AdviceList result;
    const auto &report = ctx.report;
    for (auto &stream : expr.streams()) {
        auto value = stream.operand->unwrapImplicitConversions().as_if<IntegerLiteral>();
        if (!value || !value->isDeclaredUnsized ||
            ctx.find("unsized-concat", value->sourceRange.start()))
            continue;
        result.push_back(
            {"KL-RTL-010",
             value->sourceRange.start(),
             report.local(
                 "Unsized integer in a streaming concatenation. Check the intended width.",
                 "ストリーミング連結に幅指定のない整数があります。意図した幅を確認してください。"),
             {{"literalWidth", value->type->getBitWidth()}},
             {{expr.sourceRange.start(),
               report.local("streaming concatenation", "ストリーミング連結")}}});
    }
    return result;
}

AdviceList inspectLiteralWidth(const BinaryExpression &expr, const Report &report) {
    if (!OpInfo::isRelational(expr.op) && expr.op != BinaryOperator::Equality &&
        expr.op != BinaryOperator::Inequality)
        return {};
    const auto &left = expr.left().unwrapImplicitConversions();
    const auto &right = expr.right().unwrapImplicitConversions();
    bool onLeft = left.kind == ExpressionKind::IntegerLiteral;
    auto literal = (onLeft ? left : right).as_if<IntegerLiteral>();
    const auto &other = onLeft ? right : left;
    if (!literal || literal->isDeclaredUnsized || literal->type->isSigned() ||
        literal->getValue().hasUnknown() || !other.type->isIntegral() || other.type->isSigned() ||
        other.kind == ExpressionKind::IntegerLiteral || other.getConstant())
        return {};
    const auto &effective = onLeft ? expr.left() : expr.right();
    auto from = literal->type->getBitWidth(), to = effective.type->getBitWidth();
    if (from >= to || other.type->getBitWidth() != to)
        return {};
    auto message =
        report.local("Sized literal extended in comparison (", "比較の定数が幅拡張されます（") +
        std::to_string(from) + " → " + std::to_string(to) +
        report.local(" bits). Check whether the different widths are intentional.",
                     " ビット）。幅の違いが意図どおりか確認してください。");
    return {{"KL-RTL-011",
             literal->sourceRange.start(),
             std::move(message),
             {{"operator", OpInfo::getText(expr.op)},
              {"fromWidth", from},
              {"toWidth", to},
              {"side", onLeft ? "left" : "right"}},
             {{other.sourceRange.start(), report.local("other operand", "もう一方のオペランド")}}}};
}
} // namespace kl
