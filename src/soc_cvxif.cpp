// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "soc.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/Expression.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

// CV-X-IF compressed and issue interfaces: readiness completes a handshake.
// The separate acceptance response can reject the request. Restrict this to
// unused interfaces so a connected coprocessor can provide backpressure.
AdviceList inspectSocCvxif(const InstanceSymbol &instance, const Report &report) {
    if (!instance.isModule() || !instance.arrayPath.empty() || !instance.getSyntax())
        return {};
    const PortSymbol *request = nullptr;
    const PortSymbol *response = nullptr;
    const Expression *value = nullptr;
    for (auto connection : instance.getPortConnections()) {
        auto port = connection->port.as_if<PortSymbol>();
        if (!port)
            continue;
        if (port->name == "cvxif_req_o" && port->direction == ArgumentDirection::Out &&
            !connection->getExpression())
            request = port;
        if (port->name == "cvxif_resp_i" && port->direction == ArgumentDirection::In) {
            response = port;
            value = connection->getExpression();
        }
    }
    if (!request || !response || !value)
        return {};
    auto type = response->getType().getCanonicalType().as_if<PackedStructType>();
    if (!type)
        return {};
    const FieldSymbol *compressed = nullptr;
    const FieldSymbol *issue = nullptr;
    for (auto &field : type->membersOfType<FieldSymbol>()) {
        if (!field.getType().isScalar())
            continue;
        if (field.name == "compressed_ready")
            compressed = &field;
        if (field.name == "issue_ready")
            issue = &field;
    }
    if (!compressed || !issue)
        return {};
    EvalContext context(instance);
    auto bits = value->eval(context);
    if (!bits.isInteger() || bits.hasUnknown() || bits.isTrue())
        return {};
    auto site = value->sourceRange;
    return {
        {"KL-TB-029",
         site.start(),
         report.local("An all-zero CV-X-IF response holds compressed_ready and issue_ready low. "
                      "If the core can issue requests, complete the handshakes and reject "
                      "unsupported instructions using the acceptance fields.",
                      "CV-X-IF 応答を全ビット 0 に固定すると compressed_ready と issue_ready が"
                      "上がりません。要求が発生する構成では、応答を返し、未対応の命令は "
                      "accept で拒否してください。"),
         {{"requestPort", request->name},
          {"responsePort", response->name},
          {"compressedReady", false},
          {"issueReady", false}},
         {{compressed->location, report.local("compressed request ready", "圧縮命令の応答可否")},
          {issue->location, report.local("issue request ready", "命令発行の応答可否")}},
         site.end()}};
}
} // namespace kl
