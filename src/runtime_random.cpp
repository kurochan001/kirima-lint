// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "runtime_checks.h"
#include <cstdlib>
#include <limits>
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

// IEEE 1800-2023 11.4.3 and 20.14.1. $random returns a signed value and the
// remainder takes the sign of the first operand. keptBits is the width that
// an enclosing conversion preserves. Two's complement wraps a power of two
// back into range once the upper bits are dropped.
AdviceList inspectRandomModulo(const BinaryExpression &expr, uint64_t keptBits,
                               const Report &report) {
    if (expr.op != BinaryOperator::Mod || !expr.type->isIntegral() || !expr.type->isSigned())
        return {};
    auto call = expr.left().unwrapImplicitConversions().as_if<CallExpression>();
    if (!call || !call->isSystemCall() || call->getSubroutineName() != "$random")
        return {};
    Json evidence = {{"function", "$random"}};
    std::string range;
    EvalContext ctx(std::get<1>(call->subroutine).scope->asSymbol());
    auto value = expr.right().eval(ctx);
    auto divisor =
        value.isInteger() && !value.hasUnknown() ? value.integer().as<int32_t>() : std::nullopt;
    if (divisor) {
        // The sign of the divisor does not affect the remainder.
        if (*divisor == std::numeric_limits<int32_t>::min())
            return {};
        *divisor = std::abs(*divisor);
        if (*divisor <= 1)
            return {};
        const bool power = (*divisor & (*divisor - 1)) == 0;
        if (power && keptBits && keptBits < 32 && (uint64_t(1) << keptBits) <= uint64_t(*divisor))
            return {};
        evidence["divisor"] = *divisor;
        evidence["minimum"] = 1 - *divisor;
        evidence["maximum"] = *divisor - 1;
        range = " (" + std::to_string(1 - *divisor) + report.local(" to ", " 〜 ") +
                std::to_string(*divisor - 1) + ")";
    }
    auto site = expr.sourceRange;
    return {{"KL-RAND-005",
             site.start(),
             report.local("$random is signed, so this remainder can be negative",
                          "$random は符号付きなので、この剰余は負になることがあります") +
                 range +
                 report.local(". Use $urandom_range or $urandom for a nonnegative value.",
                              "。0 以上の値には $urandom_range か $urandom を使ってください。"),
             std::move(evidence),
             {{call->sourceRange.start(), report.local("signed source", "符号付きの乱数")}},
             site.end()}};
}
} // namespace kl
