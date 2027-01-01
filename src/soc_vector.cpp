// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "soc.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/InstanceSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// IEEE 1800-2023 9.2.2.2 and 10.4.1. This is a VM compatibility
// check for a process dependency, not proof of a signal-level cycle.
const ValueSymbol *signal(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    if (v.kind != ExpressionKind::NamedValue || !v.type->isSimpleBitVector() ||
        v.type->getBitWidth() != expr.type->getBitWidth())
        return nullptr;
    auto s = v.getSymbolReference();
    if (!s || (s->kind != SymbolKind::Variable && s->kind != SymbolKind::Net))
        return nullptr;
    return &s->as<ValueSymbol>();
}

const AssignmentExpression *write(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto a = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
    return a && a->isBlocking() && !a->isCompound() && !a->timingControl ? a : nullptr;
}

struct Override {
    const ValueSymbol *target;
    const ValueSymbol *guard;
    const AssignmentExpression *first;
    const AssignmentExpression *last;
};

// Match only adjacent whole-variable assignments: q = a; if (sel) q = b;
// An if/else with exactly one write along each path is the control.
std::optional<Override> pairOf(const Statement &first, const Statement &second) {
    auto a = write(first);
    auto branch = sequenceBody(second).as_if<ConditionalStatement>();
    if (!a || !branch || branch->ifFalse || branch->conditions.size() != 1 ||
        branch->conditions.front().pattern)
        return {};
    auto b = write(branch->ifTrue);
    auto guard = signal(*branch->conditions.front().expr);
    auto target = signal(a->left());
    if (!b || !guard || guard->getType().getBitWidth() != 1 || !target || target == guard ||
        target != signal(b->left()))
        return {};
    return Override{target, guard, a, b};
}

bool selector(const Override &pair) {
    if (pair.target->getType().getBitWidth() != 1)
        return false;
    EvalContext context(*pair.target);
    auto a = pair.first->right().eval(context);
    auto b = pair.last->right().eval(context);
    return a.isInteger() && b.isInteger() && !a.hasUnknown() && !b.hasUnknown() &&
           a.isTrue() != b.isTrue();
}

struct Observation {
    Override select;
    const AssignmentExpression *read;
    const ValueSymbol *enable;
};
} // namespace

AdviceList inspectSocVector(const InstanceBodySymbol &body, const Report &report) {
    std::map<const ValueSymbol *, Override> muxes;
    std::vector<Observation> observers;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (proc.isFromAssertion || proc.procedureKind != ProceduralBlockKind::AlwaysComb)
            continue;
        auto list = sequenceBody(proc.getBody()).as_if<StatementList>();
        if (!list || list->list.size() < 2 || list->list.size() > 4)
            continue;
        auto items = list->list;
        auto pair = pairOf(*items[0], *items[1]);
        if (!pair)
            continue;
        if (items.size() == 2) {
            muxes.emplace(pair->target, *pair);
            continue;
        }
        // The selector's block also reads the result into a different signal.
        // Require a simple observation, optionally guarded with a constant default.
        if (!selector(*pair))
            continue;
        if (items.size() == 3) {
            if (auto read = write(*items[2]))
                observers.push_back({*pair, read, nullptr});
        } else if (auto capture = pairOf(*items[2], *items[3])) {
            EvalContext context(body);
            if (capture->first->right().eval(context).isInteger())
                observers.push_back({*pair, capture->last, capture->guard});
        }
    }

    AdviceList result;
    for (auto &[select, read, enable] : observers) {
        auto consumer = signal(read->left());
        auto found = muxes.find(signal(read->right()));
        if (!consumer || found == muxes.end())
            continue;
        auto &mux = found->second;
        if (mux.guard != select.target || consumer == mux.target || consumer == select.target)
            continue;
        // Avoid mistaking a direct data dependency through the consumer for
        // the two independent paths of the CVA6 trap-vector reproducer.
        auto external = [&](const ValueSymbol *s) {
            return s && s != select.target && s != mux.target && s != consumer;
        };
        auto a = signal(mux.first->right());
        auto b = signal(mux.last->right());
        if (!external(a) || !external(b) || a == b || !external(select.guard) ||
            (enable && !external(enable)))
            continue;
        auto site = mux.last->left().sourceRange;
        result.push_back(
            {"KL-RTL-056",
             site.start(),
             report.local(
                 "The selector block reads back this mux result. With distinct inputs these "
                 "always_comb blocks may fail to settle in the kirimasim 0.7.5 VM. Try an "
                 "if/else that writes the result once.",
                 "選択信号を作る処理がこの選択結果も読みます。入力値が異なると kirimasim "
                 "0.7.5 VM で 2 つの always_comb が収束しない場合があります。if/else で結果を"
                 "一度だけ代入する形を試してください。"),
             {{"selector", select.target->name},
              {"selected", mux.target->name},
              {"consumer", consumer->name}},
             {{mux.first->left().sourceRange.start(),
               report.local("default assignment", "既定の代入")},
              {select.last->left().sourceRange.start(),
               report.local("selector update", "選択信号の更新")},
              {read->right().sourceRange.start(), report.local("result read", "選択結果の参照")}},
             site.end()});
    }
    return result;
}
} // namespace kl
