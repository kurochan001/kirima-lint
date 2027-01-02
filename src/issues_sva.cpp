// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "issues.h"
#include <algorithm>
#include <map>
#include <set>
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Look through clocks, disable iff and named properties.
const AssertionExpr &unwrap(const AssertionExpr &expr) {
    if (auto clocked = expr.as_if<ClockingAssertionExpr>())
        return unwrap(clocked->expr);
    if (auto disable = expr.as_if<DisableIffAssertionExpr>())
        return unwrap(disable->expr);
    if (auto simple = expr.as_if<SimpleAssertionExpr>(); simple && !simple->repetition)
        if (auto named = simple->expr.as_if<AssertionInstanceExpression>();
            named && !named->isRecursiveProperty)
            return unwrap(named->body);
    return expr;
}

bool alwaysTrue(const AssertionExpr &expr) {
    auto simple = unwrap(expr).as_if<SimpleAssertionExpr>();
    if (!simple || simple->repetition)
        return false;
    auto literal = simple->expr.unwrapImplicitConversions().as_if<IntegerLiteral>();
    if (!literal)
        return false;
    // logic_t overloads &&, so a null check has to come first on its own.
    auto value = literal->getValue();
    return !value.hasUnknown() && bool(value != 0);
}

bool isEmpty(const Statement *stmt) {
    if (!stmt || stmt->kind == StatementKind::Empty)
        return true;
    if (auto block = stmt->as_if<BlockStatement>())
        return isEmpty(&block->body);
    auto list = stmt->as_if<StatementList>();
    return list && std::all_of(list->list.begin(), list->list.end(), isEmpty);
}

// A pass statement that starts with a condition can tell a real match apart.
bool isConditional(const Statement &stmt) {
    if (auto block = stmt.as_if<BlockStatement>())
        return isConditional(block->body);
    auto list = stmt.as_if<StatementList>();
    if (list)
        return std::all_of(list->list.begin(), list->list.end(),
                           [](auto item) { return isConditional(*item); });
    return stmt.kind == StatementKind::Conditional || stmt.kind == StatementKind::Case;
}

// IEEE 1800-2023 Table 20-5. The first argument of $assertcontrol.
enum Control { On = 3, Off = 4, Kill = 5, PassOff = 7, VacuousOff = 11 };

bool endsRun(const Statement &stmt) {
    auto line = stmt.as_if<ExpressionStatement>();
    auto call = line ? line->expr.as_if<CallExpression>() : nullptr;
    return call && call->isSystemCall() && call->getSubroutineName() == "$finish";
}

struct Controls : ASTVisitor<Controls, VisitFlags::AllGood> {
    // What a process or a routine does without a condition.
    struct Routine {
        std::vector<const CallExpression *> off; // for the whole design
        std::set<SourceLocation> calls;
        bool method = false;
    };
    // By declaration, which the instances of a module have in common. Processes
    // have no location of their own here.
    std::map<SourceLocation, Routine> routines;
    std::set<SourceLocation> called;
    SourceLocation current;
    bool on = false, vacuousOff = false;
    int guarded = 0;

    // A library can call a method, for example a UVM phase, where no call is
    // visible. Any other routine has to be reached from a process.
    std::vector<const CallExpression *> off() const {
        std::vector<const CallExpression *> result;
        std::vector<SourceLocation> next{SourceLocation()};
        for (auto &[place, routine] : routines)
            if (routine.method && !called.contains(place))
                next.push_back(place);
        std::set<SourceLocation> reached(next.begin(), next.end());
        while (!next.empty()) {
            auto routine = routines.find(next.back());
            next.pop_back();
            if (routine == routines.end())
                continue;
            result.insert(result.end(), routine->second.off.begin(), routine->second.off.end());
            for (auto place : routine->second.calls)
                if (reached.insert(place).second)
                    next.push_back(place);
        }
        return result;
    }

    void handle(const SubroutineSymbol &symbol) {
        auto scope = symbol.getParentScope();
        current = symbol.location;
        routines[current].method = scope && scope->asSymbol().kind == SymbolKind::ClassType;
        visitDefault(symbol);
        current = {};
    }
    // Assertions that stop right before the end of the run miss nothing.
    void handle(const StatementList &list) {
        size_t last = 0;
        for (size_t i = 0; i < list.list.size(); ++i)
            if (endsRun(*list.list[i]))
                last = i;
        size_t ending = last;
        while (ending > 0 && !suspends(*list.list[ending - 1]))
            --ending;
        for (size_t i = 0; i < list.list.size(); ++i) {
            const bool harmless = last && i >= ending && i < last;
            guarded += harmless;
            list.list[i]->visit(*this);
            guarded -= harmless;
        }
    }

    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated())
            visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    // A condition, such as a plusarg, makes the change a choice of the run.
    template <typename T> void choice(const T &stmt) {
        ++guarded;
        visitDefault(stmt);
        --guarded;
    }
    void handle(const ConditionalStatement &stmt) { choice(stmt); }
    void handle(const CaseStatement &stmt) { choice(stmt); }

    void handle(const CallExpression &call) {
        visitDefault(call);
        if (auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine)) {
            called.insert((*method)->location);
            if (!guarded)
                routines[current].calls.insert((*method)->location);
            return;
        }
        auto name = call.getSubroutineName();
        auto args = call.arguments();
        int control = 0;
        if (name == "$asserton")
            control = On;
        else if (name == "$assertoff")
            control = Off;
        else if (name == "$assertkill")
            control = Kill;
        else if (name == "$assertvacuousoff")
            control = VacuousOff;
        else if (name == "$assertpassoff")
            control = PassOff;
        else if (name == "$assertcontrol" && !args.empty()) {
            auto literal = args[0]->unwrapImplicitConversions().as_if<IntegerLiteral>();
            if (!literal) {
                on = vacuousOff = true; // not known here
                return;
            }
            control = literal->getValue().as<int>().value_or(0);
        }
        on |= control == On;
        vacuousOff |= control == VacuousOff || control == PassOff;
        // A second argument names scopes or kinds, so the effect is limited.
        if ((control == Off || control == Kill) && !guarded && args.size() <= 1)
            routines[current].off.push_back(&call);
    }
};
} // namespace

bool disablesVacuousPass(const RootSymbol &root) {
    Controls controls;
    root.visit(controls);
    return controls.vacuousOff;
}

// IEEE 1800-2023 16.14.1, 16.14.3 and 20.11. The pass statement runs for every
// success, and an implication without a match of its antecedent succeeds.
AdviceList inspectPassAction(const ConcurrentAssertionStatement &stmt, const Report &report) {
    if (isEmpty(stmt.ifTrue) || stmt.assertionKind == AssertionKind::CoverSequence ||
        stmt.assertionKind == AssertionKind::Expect || isConditional(*stmt.ifTrue))
        return {};
    auto &body = unwrap(stmt.propertySpec);
    auto implication = body.as_if<BinaryAssertionExpr>();
    std::string_view op;
    if (implication && implication->op == BinaryAssertionOperator::OverlappedImplication)
        op = "|->";
    else if (implication && implication->op == BinaryAssertionOperator::NonOverlappedImplication)
        op = "|=>";
    if (op.empty() || alwaysTrue(implication->left))
        return {};
    std::string_view directive = stmt.assertionKind == AssertionKind::Assert   ? "assert"
                                 : stmt.assertionKind == AssertionKind::Assume ? "assume"
                                                                               : "cover";
    auto site = stmt.ifTrue->sourceRange;
    return {{"KL-SVA-022",
             site.start(),
             report.local("This pass action also runs when the antecedent does not match, because "
                          "that is a vacuous success. To count real matches, cover the sequence "
                          "without an implication.",
                          "このパス動作は、前件が成立しなかったときにも実行されます。"
                          "空成立も成功に数えるためです。実際の成立を数えるには、"
                          "含意を使わないシーケンスを cover で測定してください。"),
             {{"operator", op}, {"directive", directive}},
             {},
             site.end()}};
}

// IEEE 1800-2023 20.11. $assertoff without arguments stops every assertion of
// the design until $asserton.
AdviceList inspectAssertionControl(const RootSymbol &root, const Report &report) {
    Controls controls;
    root.visit(controls);
    AdviceList result;
    if (controls.on)
        return result;
    for (auto call : controls.off()) {
        auto site = invocationRange(*call);
        result.push_back(
            {"KL-SVA-023",
             site.start(),
             report.local("This call stops all assertions, and nothing in the design turns them on "
                          "again. Call $asserton after the phase to skip, or name the assertions "
                          "to stop.",
                          "この呼び出しで、すべてのアサーションが止まります。再開する呼び出しは"
                          "設計の中にありません。止めたい期間の後で $asserton を呼ぶか、"
                          "止める対象を指定してください。"),
             {{"call", call->getSubroutineName()}},
             {},
             site.end()});
    }
    return result;
}
} // namespace kl
