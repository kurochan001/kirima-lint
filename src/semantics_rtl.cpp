// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "semantics.h"
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
// IEEE 1800-2023 11.4.14. A stream that is narrower than a fixed-size target is
// left-aligned and the remaining bits on the right are zero. An ordinary
// assignment of a narrower value fills the left side instead.
AdviceList inspectStreamPadding(const ConversionExpression &expr, const Report &report) {
    if (expr.conversionKind != ConversionKind::StreamingConcat)
        return {};
    auto stream = expr.operand().as_if<StreamingConcatenationExpression>();
    if (!stream || !stream->isFixedSize() || !expr.type->isFixedSize())
        return {};
    const uint64_t from = stream->getBitstreamWidth(), to = expr.type->getBitstreamWidth();
    if (!from || from >= to)
        return {};
    return {{"KL-RTL-063",
             stream->sourceRange.start(),
             report.local("The stream is narrower than the target. It is left-aligned and the low "
                          "bits become zero. Match the widths or assign through a variable of the "
                          "stream width.",
                          "ストリームが代入先より狭いため、左詰めになり下位ビットが 0 になります。"
                          "幅をそろえるか、同じ幅の変数を経由して代入してください。"),
             {{"streamWidth", from}, {"targetWidth", to}, {"zeroBits", to - from}},
             {},
             stream->sourceRange.end()}};
}
} // namespace kl
