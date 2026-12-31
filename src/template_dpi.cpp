// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "template_checks.h"
#include <slang/ast/expressions/CallExpression.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/symbols/SubroutineSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

AdviceList inspectDpiSlice(const CallExpression &call, const Report &report) {
    if (call.isSystemCall())
        return {};
    auto method = std::get<const SubroutineSymbol *>(call.subroutine);
    if (!method || !method->flags.has(MethodFlags::DPIImport))
        return {};
    auto formals = method->getArguments();
    auto actuals = call.arguments();
    if (formals.size() != actuals.size())
        return {};

    // The pinned template probe is a one-dimensional input. Dynamic arrays,
    // queues and whole fixed-size arrays are supported in the same release.
    AdviceList result;
    for (size_t i = 0; i < actuals.size(); ++i) {
        auto &formal = *formals[i];
        auto open = formal.getType().getCanonicalType().as_if<DPIOpenArrayType>();
        if (formal.direction != ArgumentDirection::In || !open || open->isPacked ||
            !open->elementType.isIntegral())
            continue;
        auto slice = actuals[i]->unwrapImplicitConversions().as_if<RangeSelectExpression>();
        if (!slice)
            continue;
        auto array = slice->value().type->getCanonicalType().as_if<FixedSizeUnpackedArrayType>();
        if (!array || !array->elementType.isIntegral())
            continue;
        auto site = slice->sourceRange;
        result.push_back(
            {"KL-TB-018",
             site.start(),
             report.local("kirimasim 0.7.4 rejects a fixed-array slice passed to a DPI-C open "
                          "array. Check the target version or copy the slice to a separate array.",
                          "kirimasim 0.7.4 では固定長配列のスライスを DPI-C のオープン配列に"
                          "渡せません。対象版を確認するか、別の配列にコピーしてください。"),
             {{"target", "kirimasim 0.7.4"},
              {"subroutine", method->name},
              {"formal", formal.name},
              {"argument", i + 1}},
             {{formal.location, report.local("DPI-C open array", "DPI-C のオープン配列")}},
             site.end()});
    }
    return result;
}
} // namespace kl
