// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

AdviceList inspectBridgeNames(const InstanceBodySymbol &body, const Report &report) {
    if (!body.parentInstance || !body.parentInstance->isModule())
        return {};
    // The bridge resolves one digital pin in one module, folding ASCII only.
    // Use internal symbols so a port and its net are counted only once.
    std::map<std::string, const Symbol *> first;
    AdviceList result;
    for (auto &symbol : body.members()) {
        if ((symbol.kind != SymbolKind::Net && symbol.kind != SymbolKind::Variable) ||
            symbol.name.empty() || !symbol.location)
            continue;
        auto &type = symbol.as<ValueSymbol>().getType();
        if (!type.isSimpleBitVector() || type.getBitWidth() != 1)
            continue;
        std::string key(symbol.name);
        for (char &c : key)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        auto [it, inserted] = first.try_emplace(key, &symbol);
        if (inserted || it->second->name == symbol.name)
            continue;
        auto &other = *it->second;
        // Use the parser token's range. A bound name omits the leading
        // backslash of an escaped identifier.
        result.push_back(
            {"KL-AMS-001",
             symbol.location,
             report.local("These one-bit signals differ only in letter case. kirimasim-ams "
                          "cannot distinguish them during bridge lookup in this module.",
                          "同じモジュール内に大文字と小文字だけが違う 1 ビット信号があります。"
                          "kirimasim-ams のブリッジからは区別できません。"),
             {{"name", symbol.name}, {"otherName", other.name}, {"lookupKey", key}},
             {{other.location, report.local("conflicting signal", "名前が競合する信号")}}});
    }
    return result;
}
} // namespace kl
