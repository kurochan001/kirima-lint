// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <slang/ast/SFormat.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/types/Type.h>
#include <slang/parsing/Lexer.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
SourceRange specifierRange(const Context &ctx, const StringLiteral &literal, size_t offset,
                           size_t count) {
    // SFormat counts decoded bytes. Each end can be spelled with an escape,
    // and a line continuation can occur between the percent sign and letter.
    const auto raw = literal.getRawValue();
    auto base = ctx.argumentSpelling(literal.sourceRange.start(), raw);
    size_t len = 0;
    const auto first = parsing::Lexer::getLocForStringChar(raw, offset, len);
    if (!count || !len || first < len)
        return {base, {}};
    const auto begin = first - len;
    const auto end = parsing::Lexer::getLocForStringChar(raw, offset + count - 1, len);
    if (end <= first || end > raw.size())
        return {base + begin, {}};
    return {base + begin, base + end};
}

void checkArgument(std::vector<FormatIssue> &issues, const Report &report, char spec,
                   SourceRange format, const Expression &arg) {
    if (spec == 'b' || spec == 'B') {
        auto call = arg.as_if<CallExpression>();
        if (!call || !call->isSystemCall() || call->getSubroutineName() != "exists" ||
            call->arguments().empty() || !call->arguments()[0]->type->isAssociativeArray())
            return;
        const auto width = arg.type->getBitWidth();
        if (width <= 1)
            return;
        issues.push_back(
            {"KL-TB-002",
             invocationRange(*call),
             format,
             report.local("Associative array exists() returns int. %b uses the full width. "
                          "For one binary digit, consider %0b.",
                          "連想配列の exists() は int を返すため、%b は全幅で表示します。"
                          "1 桁を意図するなら %0b を検討してください。"),
             {{"format", "%b"}, {"returnType", arg.type->toString()}, {"defaultWidth", width}}});
    }
    if (spec == 's' || spec == 'S') {
        auto cond = arg.as_if<ConditionalExpression>();
        if (!cond || cond->knownSide() || !cond->type->isIntegral())
            return;
        auto left = cond->left().unwrapImplicitConversions().as_if<StringLiteral>();
        auto right = cond->right().unwrapImplicitConversions().as_if<StringLiteral>();
        if (!left || !right || left->getValue().size() == right->getValue().size())
            return;
        issues.push_back(
            {"KL-TB-003",
             SourceRange(cond->opLoc, {}),
             format,
             report.local("The two literals share a packed width. Check %s padding. "
                          "If lengths must be preserved, convert both branches to string.",
                          "異なる長さのリテラルが共通のビット幅になります。%s の余白を確認し、"
                          "長さを保つ場合は両分岐を string に変換してください。"),
             {{"format", "%s"},
              {"leftBytes", left->getValue().size()},
              {"rightBytes", right->getValue().size()},
              {"packedWidth", cond->type->getBitWidth()}}});
    }
}
} // namespace

std::vector<FormatIssue> inspectFormats(const CallExpression &call, const Context &ctx) {
    auto name = call.getSubroutineName();
    const bool single = name == "$sformatf";
    const bool file = name == "$fdisplay" || name == "$fwrite";
    if (!single && !file && name != "$display" && name != "$write")
        return {};

    std::vector<FormatIssue> issues;
    auto args = call.arguments();
    size_t next = file ? 1 : 0;
    while (next < args.size()) {
        auto literal = args[next++]->unwrapImplicitConversions().as_if<StringLiteral>();
        if (!literal) {
            if (single)
                break;
            continue;
        }
        bool valid = true;
        auto onArg = [&](char spec, size_t offset, size_t count,
                         const SFormat::FormatOptions &opts) {
            if (spec == 'm' || spec == 'M' || spec == 'l' || spec == 'L')
                return;
            if (next == args.size()) {
                valid = false;
                return;
            }
            auto &value = args[next++]->unwrapImplicitConversions();
            if (opts.width || opts.zeroPad || opts.leftJustify ||
                (spec != 'b' && spec != 'B' && spec != 's' && spec != 'S'))
                return;
            checkArgument(issues, ctx.report, spec, specifierRange(ctx, *literal, offset, count),
                          value);
        };
        auto onError = [&](DiagCode, size_t, size_t, std::optional<char>) { valid = false; };
        if (!SFormat::parse(literal->getValue(), [](std::string_view) {}, onArg, onError) || !valid)
            return {};
        if (single)
            break;
    }
    return issues;
}
} // namespace kl
