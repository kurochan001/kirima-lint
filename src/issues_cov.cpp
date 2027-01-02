// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "issues.h"
#include <algorithm>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/CoverSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
struct Interval {
    int64_t low, high;
};
using Values = std::vector<Interval>;
using Sequence = std::vector<int64_t>;

struct Contents {
    std::optional<Values> values;               // none if anything is not known
    std::optional<std::vector<Sequence>> steps; // the same for transitions
};

struct BinReader {
    const CoverpointSymbol &point;

    std::optional<int64_t> number(const Expression &expr) const {
        EvalContext ctx(point);
        auto value = expr.eval(ctx);
        if (!value.isInteger() || value.hasUnknown())
            return std::nullopt;
        return value.integer().as<int64_t>();
    }
    std::optional<Interval> interval(const Expression &expr) const {
        auto range = expr.as_if<ValueRangeExpression>();
        if (!range) {
            auto value = number(expr);
            return value ? std::optional(Interval{*value, *value}) : std::nullopt;
        }
        if (range->rangeKind != ValueRangeKind::Simple)
            return std::nullopt;
        auto low = number(range->left()), high = number(range->right());
        if (!low || !high || *low > *high)
            return std::nullopt;
        return Interval{*low, *high};
    }

    // skipUnknown reads an excluded set, where a smaller set is the safe side.
    Contents read(const CoverageBinSymbol &bin, bool skipUnknown) const {
        Contents result;
        if (bin.isWildcard || bin.isDefault || bin.isDefaultSequence || bin.getSetCoverageExpr() ||
            bin.getCrossSelectExpr() || (skipUnknown && (bin.getIffExpr() || bin.getWithExpr())))
            return result;
        if (!bin.getTransList().empty()) {
            std::vector<Sequence> steps;
            for (auto &set : bin.getTransList()) {
                Sequence path;
                for (auto &list : set) {
                    auto value = list.items.size() == 1 && !list.repeatFrom
                                     ? interval(*list.items[0])
                                     : std::nullopt;
                    if (!value || value->low != value->high) {
                        path.clear();
                        break;
                    }
                    path.push_back(value->low);
                }
                if (!path.empty())
                    steps.push_back(std::move(path));
                else if (!skipUnknown)
                    return result;
            }
            result.steps = std::move(steps);
            return result;
        }
        Values values;
        for (auto expr : bin.getValues()) {
            if (auto item = interval(*expr))
                values.push_back(*item);
            else if (!skipUnknown)
                return result;
        }
        if (!values.empty())
            result.values = std::move(values);
        return result;
    }
};

struct Excluded {
    const CoverageBinSymbol *bin;
    Interval range;
};

// Bins that together remove every value of the range, or nothing.
std::vector<const CoverageBinSymbol *> cover(Interval range, const std::vector<Excluded> &sorted) {
    std::vector<const CoverageBinSymbol *> used;
    auto next = range.low;
    for (auto &item : sorted) {
        if (item.range.high < next)
            continue;
        if (item.range.low > next)
            break;
        used.push_back(item.bin);
        if (item.range.high >= range.high)
            return used;
        next = item.range.high + 1;
    }
    return {};
}
} // namespace

// IEEE 1800-2023 19.5.5, 19.5.6 and 19.11. Ignored and illegal values leave
// every other bin. A bin without any value left is not counted at all.
AdviceList inspectEmptyBins(const CoverpointSymbol &point, const Report &report) {
    BinReader reader{point};
    std::vector<Excluded> excluded;
    std::vector<std::pair<const CoverageBinSymbol *, Sequence>> paths;
    for (auto &bin : point.membersOfType<CoverageBinSymbol>()) {
        if (bin.binsKind == CoverageBinSymbol::Bins)
            continue;
        auto contents = reader.read(bin, true);
        if (contents.values)
            for (auto &range : *contents.values)
                excluded.push_back({&bin, range});
        if (contents.steps)
            for (auto &path : *contents.steps)
                paths.emplace_back(&bin, path);
    }
    std::stable_sort(excluded.begin(), excluded.end(),
                     [](auto &a, auto &b) { return a.range.low < b.range.low; });

    AdviceList result;
    for (auto &bin : point.membersOfType<CoverageBinSymbol>()) {
        if (bin.binsKind != CoverageBinSymbol::Bins)
            continue;
        auto contents = reader.read(bin, false);
        std::vector<const CoverageBinSymbol *> by;
        bool empty = contents.values || (contents.steps && !contents.steps->empty());
        auto remove = [&](std::vector<const CoverageBinSymbol *> used) {
            empty &= !used.empty();
            for (auto item : used)
                if (std::find(by.begin(), by.end(), item) == by.end())
                    by.push_back(item);
        };
        if (contents.values)
            for (auto &range : *contents.values)
                remove(cover(range, excluded));
        if (contents.steps) {
            for (auto &path : *contents.steps) {
                auto hit = std::find_if(paths.begin(), paths.end(), [&](auto &item) {
                    return std::search(path.begin(), path.end(), item.second.begin(),
                                       item.second.end()) != path.end();
                });
                remove(hit == paths.end() ? std::vector<const CoverageBinSymbol *>{}
                                          : std::vector{hit->first});
            }
        }
        if (!empty || by.empty())
            continue;
        Json names = Json::array();
        std::vector<std::pair<SourceLocation, std::string>> related;
        for (auto item : by) {
            names.push_back(item->name);
            related.emplace_back(item->location,
                                 report.local("excluding bin", "値を除いているビン"));
        }
        result.push_back(
            {"KL-COV-013",
             bin.location,
             report.local("ignore_bins or illegal_bins remove everything from this bin, so it is "
                          "not counted and the coverage can reach 100% without it. Check the "
                          "ranges.",
                          "ignore_bins か illegal_bins がこのビンの対象をすべて除いています。"
                          "ビンは集計から外れ、測定しないまま 100% になることがあります。"
                          "範囲を確認してください。"),
             {{"bin", bin.name},
              {"kind", contents.values ? "value" : "transition"},
              {"excludedBy", std::move(names)}},
             std::move(related),
             bin.location + bin.name.size()});
    }
    return result;
}
} // namespace kl
