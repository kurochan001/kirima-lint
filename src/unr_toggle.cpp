// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "unr.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/symbols/MemberSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Driver analysis can merge several writes by one procedure and omits force.
// Keep each direct assignment, and conservatively disqualify the declaration
// across canonical instances when a write may bypass a simple named target.
struct WriteCollector : ASTVisitor<WriteCollector, VisitFlags::AllCanonical> {
    UnrWrites writes;
    bool indirect = false;

    // A force through a child's ref port names the formal, not this actual.
    void handle(const InstanceSymbol &instance) {
        for (auto conn : instance.getPortConnections()) {
            auto port = conn->port.as_if<PortSymbol>();
            if (port && port->direction == ArgumentDirection::Ref) {
                if (auto actual = conn->getExpression()) {
                    bool saved = indirect;
                    indirect = true;
                    actual->visit(*this);
                    indirect = saved;
                }
            }
        }
        visitDefault(instance);
    }

    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated() && writes.bodies.insert(&body).second)
            visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void handle(const ValueExpressionBase &expr) {
        if (!indirect)
            return;
        if (expr.symbol.kind == SymbolKind::Variable)
            writes.excluded.insert(expr.symbol.location);
        // A modport names its own port, not the interface variable behind it.
        else if (auto port = expr.symbol.as_if<ModportPortSymbol>())
            if (auto actual = port->getConnectionExpr())
                actual->visit(*this);
    }
    template <typename T> void exclude(const T &node) {
        bool saved = indirect;
        indirect = true;
        visitDefault(node);
        indirect = saved;
    }
    void handle(const ProceduralAssignStatement &stmt) { exclude(stmt); }
    void handle(const ProceduralDeassignStatement &stmt) { exclude(stmt); }
    void handle(const CallExpression &call) {
        if (call.hasOutputArgs() || call.getSubroutineName() == "randomize")
            exclude(call);
        else
            visitDefault(call);
    }
    void handle(const UnaryExpression &expr) {
        using Op = UnaryOperator;
        if (expr.op == Op::Preincrement || expr.op == Op::Postincrement ||
            expr.op == Op::Predecrement || expr.op == Op::Postdecrement)
            exclude(expr);
        else
            visitDefault(expr);
    }
    void handle(const AssignmentExpression &expr) {
        if (expr.timingControl)
            expr.timingControl->visit(*this);
        const auto &lhs = expr.left();
        auto symbol = lhs.kind == ExpressionKind::NamedValue ? lhs.getSymbolReference() : nullptr;
        if (!indirect && symbol && symbol->kind == SymbolKind::Variable && !expr.isCompound() &&
            !expr.isLValueArg() && !expr.timingControl)
            writes.assignments[&symbol->as<VariableSymbol>()].push_back(&expr);
        else {
            bool saved = indirect;
            indirect = true;
            lhs.visit(*this);
            indirect = saved;
        }
        expr.right().visit(*this);
    }
};

std::optional<unsigned> bitValue(const Expression &expr) {
    const auto &value = expr.unwrapImplicitConversions();
    if (auto fill = value.as_if<UnbasedUnsizedIntegerLiteral>()) {
        auto bit = fill->getLiteralValue();
        if (!bit.isUnknown())
            return unsigned(bool(bit));
    }
    if (auto literal = value.as_if<IntegerLiteral>();
        literal && !literal->getValue().hasUnknown()) {
        auto n = literal->getValue().as<uint32_t>();
        if (n && *n <= 1)
            return *n;
    }
    return {};
}

struct BitWrite {
    const VariableSymbol *variable;
    const AssignmentExpression *expr;
    unsigned value;
};

std::optional<BitWrite> bitWrite(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    auto expr = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
    if (!expr || expr->isCompound() || expr->timingControl || expr->isLValueArg() ||
        expr->left().kind != ExpressionKind::NamedValue ||
        !expr->left().type->isSimpleBitVector() || expr->left().type->getBitWidth() != 1)
        return {};
    auto symbol = expr->left().getSymbolReference();
    auto value = bitValue(expr->right());
    if (!symbol || symbol->kind != SymbolKind::Variable || !value)
        return {};
    return BitWrite{&symbol->as<VariableSymbol>(), expr, *value};
}

void inspectClocked(AdviceList &result, const UnrWrites &writes, const ProceduralBlockSymbol &block,
                    const Report &report, const analysis::AnalysisManager &manager) {
    const bool ff = block.procedureKind == ProceduralBlockKind::AlwaysFF;
    if (block.isFromAssertion || (!ff && block.procedureKind != ProceduralBlockKind::Always))
        return;
    auto timed = sequenceBody(block.getBody()).as_if<TimedStatement>();
    auto event = timed ? timed->timing.as_if<SignalEventControl>() : nullptr;
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return;
    const auto &trigger = event->expr.unwrapImplicitConversions();
    auto clock =
        trigger.kind == ExpressionKind::NamedValue ? trigger.getSymbolReference() : nullptr;
    if (!clock || (clock->kind != SymbolKind::Net && clock->kind != SymbolKind::Variable) ||
        !trigger.type->isSimpleBitVector() || trigger.type->getBitWidth() != 1)
        return;
    const bool sticky = ff && event->edge == EdgeKind::PosEdge && report.opts.enabled("KL-RTL-035");
    const bool pulse = report.opts.enabled("KL-RTL-036");
    std::optional<BitWrite> previous;
    auto check = [&](const Statement &stmt) {
        if (pulse) {
            auto next = bitWrite(stmt);
            if (next && next->expr->isNonBlocking())
                next.reset();
            if (previous && next && previous->variable == next->variable &&
                previous->value != next->value && next->variable != clock &&
                writes.exclusive(*next->variable, block, manager)) {
                auto site = previous->expr->left().sourceRange;
                result.push_back(
                    {"KL-RTL-036",
                     site.start(),
                     report.local("The next blocking write replaces this value without advancing "
                                  "time. A toggle counter comparing settled samples can miss it.",
                                  "次のブロッキング代入が同じ時刻にこの値を上書きします。"
                                  "確定した値を比較するトグル測定では途中の変化を見落とします。"),
                     {{"signal", next->variable->name},
                      {"clock", clock->name},
                      {"edge", event->edge == EdgeKind::PosEdge ? "posedge" : "negedge"},
                      {"firstValue", previous->value},
                      {"nextValue", next->value}},
                     {{next->expr->left().sourceRange.start(),
                       report.local("next write", "次の代入")},
                      {trigger.sourceRange.start(), report.local("clock", "クロック")}},
                     site.end()});
            }
            previous = next;
        }
        if (!sticky)
            return;
        auto branch = sequenceBody(stmt).as_if<ConditionalStatement>();
        if (!branch || branch->ifFalse || branch->conditions.size() != 1 ||
            branch->conditions.front().pattern || branch->conditions.front().expr->getConstant())
            return;
        auto item = bitWrite(branch->ifTrue);
        if (!item || !item->expr->isNonBlocking() || item->variable == clock)
            return;
        const auto &var = *item->variable;
        auto init = var.getInitializer();
        auto initial = init ? bitValue(*init) : std::nullopt;
        if (!initial || *initial == item->value || !writes.exclusive(var, block, manager) ||
            writes.assignments.at(&var).size() != 1)
            return;
        auto site = item->expr->left().sourceRange;
        result.push_back(
            {"KL-RTL-035",
             site.start(),
             report.local("This initialized flag is only written to ",
                          "このフラグが初期化後に書き込まれる値は ") +
                 std::to_string(item->value) +
                 report.local(
                     ". Check whether toggle coverage requires a return to its initial value.",
                     " だけです。初期値へ戻る方向のトグルが測定対象か確認してください。"),
             {{"signal", var.name},
              {"clock", clock->name},
              {"edge", "posedge"},
              {"initialValue", *initial},
              {"writeValue", item->value},
              {"missingDirection", item->value ? "fall" : "rise"}},
             {{init->sourceRange.start(), report.local("initial value", "初期値")},
              {branch->conditions.front().expr->sourceRange.start(),
               report.local("write condition", "書き込み条件")}},
             site.end()});
    };
    const auto &data = sequenceBody(timed->stmt);
    if (auto list = data.as_if<StatementList>()) {
        for (const auto *item : list->list)
            check(*item);
    } else
        check(data);
}
} // namespace

UnrWrites collectUnrWrites(const RootSymbol &root) {
    WriteCollector collector;
    root.visit(collector);
    return std::move(collector.writes);
}

bool UnrWrites::exclusive(const VariableSymbol &var, const ProceduralBlockSymbol &block,
                          const analysis::AnalysisManager &manager) const {
    if (var.getParentScope() != block.getParentScope() || !var.getParentScope() ||
        var.getParentScope()->asSymbol().kind != SymbolKind::InstanceBody ||
        var.getFirstPortBackref() || excluded.contains(var.location) || !assignments.contains(&var))
        return false;
    bool found = false;
    for (auto driver : manager.getDrivers(var)) {
        if (driver->flags == analysis::DriverFlags::Initializer)
            continue;
        if (driver->containingSymbol != &block || driver->flags != analysis::DriverFlags::None)
            return false;
        found = true;
    }
    return found;
}

CoverageFindings inspectUnrToggle(const UnrWrites &writes, const Report &report,
                                  const analysis::AnalysisManager &manager) {
    CoverageFindings result;
    for (auto body : writes.bodies) {
        if (body->getDefinition().definitionKind != DefinitionKind::Module)
            continue;
        AdviceList advice;
        for (const auto &block : body->membersOfType<ProceduralBlockSymbol>())
            inspectClocked(advice, writes, block, report, manager);
        if (!advice.empty())
            result.emplace(body, std::move(advice));
    }
    return result;
}
} // namespace kl
