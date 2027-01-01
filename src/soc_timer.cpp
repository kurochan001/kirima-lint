// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "soc.h"
#include <slang/ast/EvalContext.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>
#include <slang/ast/types/Type.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryOperator;

const ValueSymbol *signal(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    auto sym = v.kind == ExpressionKind::NamedValue ? v.getSymbolReference() : nullptr;
    if (!sym || (sym->kind != SymbolKind::Variable && sym->kind != SymbolKind::Net) ||
        !v.type->isSimpleBitVector() || v.type->isSigned())
        return nullptr;
    return &sym->as<ValueSymbol>();
}

std::string_view base(std::string_view name, std::string_view suffix) {
    return name.ends_with(suffix) ? name.substr(0, name.size() - suffix.size()) : name;
}

// Keep one level comparison, with optional enables such as pending && enabled.
// Ignore negated, compound and disabled conditions. Two comparisons can encode
// one threshold together, e.g. (p >= t) && (p != t).
bool condition(const Expression &expr, const ValueSymbol &target, const BinaryExpression *&cmp) {
    auto &v = expr.unwrapImplicitConversions();
    if (auto bin = v.as_if<BinaryExpression>()) {
        if (bin->op == Op::LogicalAnd)
            return condition(bin->left(), target, cmp) && condition(bin->right(), target, cmp);
        if (cmp || (!OpInfo::isRelational(bin->op) && bin->op != Op::Equality))
            return false;
        cmp = bin;
        return true;
    }
    if (!v.type->isSimpleBitVector() || v.type->getBitWidth() != 1)
        return false;
    EvalContext ctx(target);
    auto gate = v.eval(ctx);
    if (gate)
        return gate.isTrue();
    return v.kind == ExpressionKind::NamedValue || v.kind == ExpressionKind::ElementSelect;
}

bool pair(std::string_view value, std::string_view limit, bool timer) {
    value = base(value, "_i");
    limit = base(limit, "_i");
    if (timer)
        return value == "mtime" && limit == "mtimecmp";
    return (value == "source_priority" || value == "uart_priority" || value == "irq_priority" ||
            value == "plic_priority") &&
           (limit == "threshold_value" || limit == "threshold" || limit == "m_threshold" ||
            limit == "s_threshold" || limit == "plic_threshold");
}

void inspect(const ValueSymbol &target, const Expression &rhs, const Report &report,
             AdviceList &result) {
    auto name = base(target.name, "_o");
    bool timer = name == "timer_irq" || name == "mtip";
    if (!timer && name != "machine_irq" && name != "supervisor_irq" && name != "plic_irq" &&
        name != "meip" && name != "seip")
        return;
    auto id = timer ? "KL-RTL-055" : "KL-RTL-057";
    if (!report.opts.enabled(id) || !target.getType().isSimpleBitVector() ||
        target.getType().getBitWidth() != 1)
        return;
    const BinaryExpression *cmp = nullptr;
    if (!condition(rhs, target, cmp) || !cmp)
        return;
    auto left = signal(cmp->left()), right = signal(cmp->right());
    if (!left || !right)
        return;
    auto width = left->getType().getBitWidth();
    if (width != right->getType().getBitWidth() || (timer && width != 64))
        return;
    bool reversed = pair(right->name, left->name, timer);
    if (!reversed && !pair(left->name, right->name, timer))
        return;

    // RISC-V privileged ISA, Machine Timer Registers: equality asserts MTIP.
    // PLIC, Priority Thresholds: equality masks an interrupt notification.
    auto expected = timer ? (reversed ? Op::LessThanEqual : Op::GreaterThanEqual)
                          : (reversed ? Op::LessThan : Op::GreaterThan);
    if (cmp->op == expected)
        return;
    auto message =
        timer
            ? report.local("A RISC-V machine timer interrupt is pending while mtime >= mtimecmp. "
                           "Check both the deadline and the cycles after it.",
                           "RISC-V のマシンタイマは mtime >= mtimecmp の間、割り込みを要求します。"
                           "期限と一致した時点と、期限を過ぎた後の両方を確認してください。")
            : report.local("PLIC notification requires priority strictly above the threshold. "
                           "An equal priority must stay masked.",
                           "PLIC は優先度がしきい値を超えた場合に通知します。"
                           "同じ値のときは通知を抑えてください。");
    result.push_back({id,
                      cmp->opRange.start(),
                      std::move(message),
                      {{"target", target.name},
                       {"left", left->name},
                       {"operator", OpInfo::getText(cmp->op)},
                       {"right", right->name},
                       {"expectedOperator", OpInfo::getText(expected)},
                       {"width", width}},
                      {{target.location, report.local("interrupt signal", "割り込み信号")},
                       {(reversed ? left : right)->location,
                        timer ? report.local("timer compare register", "タイマ比較レジスタ")
                              : report.local("priority threshold", "優先度のしきい値")}},
                      cmp->opRange.end()});
}
} // namespace

AdviceList inspectSocTimer(const InstanceBodySymbol &body, const Report &report) {
    AdviceList result;
    for (auto &net : body.membersOfType<NetSymbol>()) {
        if (auto init = net.getInitializer(); init && !net.getDelay())
            inspect(net, *init, report, result);
    }
    for (auto &symbol : body.membersOfType<ContinuousAssignSymbol>()) {
        auto a = symbol.getAssignment().as_if<AssignmentExpression>();
        if (a && !symbol.getDelay()) {
            if (auto target = signal(a->left()))
                inspect(*target, a->right(), report, result);
        }
    }
    return result;
}
} // namespace kl
