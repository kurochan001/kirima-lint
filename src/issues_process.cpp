// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "evaluated.h"
#include "handbook.h"
#include "issues.h"
#include <map>
#include <set>
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
std::string_view handleKind(const Type &type) {
    auto &plain = type.getCanonicalType();
    return plain.isVirtualInterface() ? "virtual interface" : plain.isClass() ? "class" : "";
}

// A variable with a value of its own. A handle only leads to one.
bool hasValue(const Symbol &member) {
    auto variable = member.as_if<VariableSymbol>();
    return variable && !variable->flags.has(VariableFlags::Const) &&
           handleKind(variable->getType()).empty();
}

// The reads of an assignment: its right side, the indices of its target and,
// for an operator such as +=, the target.
template <typename TVisitor> void visitReads(const AssignmentExpression &expr, TVisitor &visitor) {
    expr.right().visit(visitor);
    auto target = &expr.left();
    if (expr.isCompound())
        target->visit(visitor);
    while (auto select = target->as_if<ElementSelectExpression>()) {
        select->selector().visit(visitor);
        target = &select->value();
    }
}

// Whether a method reads state of its object and not only its arguments.
struct UsesObject : ASTVisitor<UsesObject, VisitFlags::AllGood> {
    bool found = false;
    void handle(const NamedValueExpression &expr) {
        found |= expr.symbol.kind == SymbolKind::ClassProperty && hasValue(expr.symbol);
    }
    void handle(const MemberAccessExpression &expr) {
        found |= !handleKind(*expr.value().type).empty() && hasValue(expr.member);
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        found |= call.thisClass() && !call.type->isVoid();
        visitDefault(call);
    }
    void handle(const AssignmentExpression &expr) { visitReads(expr, *this); }
};

// Variables that the process assigns. An object made in the process, as in
// h = new(a), follows the signals that the process reads anyway.
struct Assigned : ASTVisitor<Assigned, VisitFlags::AllGood> {
    std::set<const Symbol *> handles;
    void handle(const AssignmentExpression &expr) {
        if (auto symbol = expr.left().getSymbolReference())
            handles.insert(symbol);
        visitDefault(expr);
    }
};

// The first read of a member through a class handle or a virtual interface.
struct ObjectReads : ASTVisitor<ObjectReads, VisitFlags::AllGood> {
    struct Found {
        std::string_view member, handle;
        SourceRange site;
    };
    std::optional<Found> found;
    std::set<const Symbol *> made;

    void add(const Expression &object, std::string_view member, SourceRange site) {
        auto handle = handleKind(*object.type);
        auto root = object.getSymbolReference();
        if (!found && !handle.empty() && !(root && made.contains(root)))
            found = {member, handle, site};
    }
    void handle(const MemberAccessExpression &expr) {
        if (hasValue(expr.member))
            add(expr.value(), expr.member.name, expr.sourceRange);
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        auto method = std::get_if<const SubroutineSymbol *>(&call.subroutine);
        if (!method) {
            visitEvaluated(call, *this);
            return;
        }
        if (call.thisClass()) {
            UsesObject state;
            (*method)->getBody().visit(state);
            if (state.found)
                add(*call.thisClass(), call.getSubroutineName(), invocationRange(call));
            call.thisClass()->visit(*this);
        }
        // An output argument is a target, and a ref argument can be one.
        auto formals = (*method)->getArguments();
        auto args = call.arguments();
        for (size_t i = 0; i < args.size(); ++i)
            if (i >= formals.size() || formals[i]->direction == ArgumentDirection::In ||
                formals[i]->direction == ArgumentDirection::InOut ||
                formals[i]->flags.has(VariableFlags::Const))
                args[i]->visit(*this);
    }
    void handle(const AssignmentExpression &expr) { visitReads(expr, *this); }
    // Names in an event control or a delay are not part of the sensitivity.
    void handle(const TimedStatement &stmt) { stmt.stmt.visit(*this); }
};
} // namespace

// IEEE 1800-2023 9.2.2.2.1 and 25.9. References to class objects add nothing
// to the implicit sensitivity, and the members of a virtual interface cannot
// be in a sensitivity list.
AdviceList inspectObjectReads(const ProceduralBlockSymbol &block, const Report &report) {
    auto body = &block.getBody();
    const auto kind = block.procedureKind;
    std::string_view process =
        kind == ProceduralBlockKind::AlwaysComb ? "always_comb" : "always_latch";
    if (kind == ProceduralBlockKind::Always) {
        auto timed = body->as_if<TimedStatement>();
        if (!timed || timed->timing.kind != TimingControlKind::ImplicitEvent)
            return {};
        body = &timed->stmt;
        process = "always @*";
    } else if (kind != ProceduralBlockKind::AlwaysComb && kind != ProceduralBlockKind::AlwaysLatch)
        return {};
    Assigned assigned;
    body->visit(assigned);
    ObjectReads reads;
    reads.made = std::move(assigned.handles);
    body->visit(reads);
    if (!reads.found)
        return {};
    auto &[member, handle, site] = *reads.found;
    return {{"KL-TB-043",
             site.start(),
             report.local("A change of this member does not start the process again, because the "
                          "implicit sensitivity does not include what the handle refers to. Copy "
                          "the value to a module variable or use an explicit event.",
                          "このメンバーが変わっても処理は再び始まりません。暗黙の感度リストは、"
                          "ハンドルが指す先の値を含まないためです。モジュールの変数に写すか、"
                          "イベントを明示してください。"),
             {{"member", member}, {"handle", handle}, {"process", process}},
             {},
             site.end()}};
}

namespace {
bool isReader(std::string_view name) {
    return name == "$fgets" || name == "$fscanf" || name == "$fread" || name == "$fgetc";
}

const CallExpression *systemCall(const Expression &expr) {
    auto &plain = withoutCasts(expr);
    auto call = plain.as_if<CallExpression>();
    return call && call->isSystemCall() ? call : nullptr;
}

bool isZero(const Expression &expr) {
    auto literal = withoutCasts(expr).as_if<IntegerLiteral>();
    return literal && bool(literal->getValue() == 0);
}

// The call in !$feof(fd) or $feof(fd) == 0, also as one term of a condition.
const CallExpression *untilEnd(const Expression &expr) {
    const CallExpression *call = nullptr;
    auto &plain = withoutCasts(expr);
    if (auto unary = plain.as_if<UnaryExpression>();
        unary && unary->op == UnaryOperator::LogicalNot)
        call = systemCall(unary->operand());
    else if (auto binary = plain.as_if<BinaryExpression>()) {
        if (binary->op == BinaryOperator::LogicalAnd) {
            call = untilEnd(binary->left());
            return call ? call : untilEnd(binary->right());
        }
        if (binary->op == BinaryOperator::Equality)
            call = isZero(binary->right())  ? systemCall(binary->left())
                   : isZero(binary->left()) ? systemCall(binary->right())
                                            : nullptr;
    }
    return call && call->getSubroutineName() == "$feof" ? call : nullptr;
}

// IEEE 1800-2023 21.3.4.3. White space in the format reads up to the next other
// character. At the end of the format it meets the end of the file together with
// the last item. A format that is not known here may do the same.
bool readsAhead(const CallExpression &read) {
    if (read.getSubroutineName() != "$fscanf" || read.arguments().size() < 2)
        return false;
    auto format = withoutCasts(*read.arguments()[1]).as_if<StringLiteral>();
    return !format ||
           (!format->getValue().empty() &&
            std::string_view(" \t\n\f").find(format->getValue().back()) != std::string_view::npos);
}

// The first read in the loop and what the loop does with it.
struct FileReads : ASTVisitor<FileReads, VisitFlags::AllGood> {
    const CallExpression *first = nullptr;
    const Symbol *result = nullptr; // variable that keeps the count
    bool checked = false;           // the loop looks at the result or at $feof
    bool followed = false;          // another action comes after the read
    bool primed = false;            // the loop uses data of an earlier read
    std::set<const Symbol *> before;

    void start(const CallExpression &read) {
        first = &read;
        auto args = read.arguments();
        const bool scan = read.getSubroutineName() == "$fscanf";
        for (size_t i = scan ? 2 : 0; i < (scan ? args.size() : std::min<size_t>(1, args.size()));
             ++i) {
            auto assign = args[i]->as_if<AssignmentExpression>();
            primed |= before.contains((assign ? assign->left() : *args[i]).getSymbolReference());
        }
    }
    void handle(const ExpressionStatement &stmt) {
        auto assign = stmt.expr.as_if<AssignmentExpression>();
        auto call = systemCall(assign ? assign->right() : stmt.expr);
        if (call && isReader(call->getSubroutineName())) {
            if (!first) {
                start(*call);
                result = assign ? wholeSignal(assign->left()) : nullptr;
                checked = assign && !result;
            }
            return;
        }
        followed |= first != nullptr;
        visitDefault(stmt);
    }
    void handle(const CallExpression &call) {
        // Any other place uses the result, for example an if condition.
        if (!first && call.isSystemCall() && isReader(call.getSubroutineName())) {
            start(call);
            checked = true;
        }
        checked |= first && call.getSubroutineName() == "$feof";
        visitDefault(call);
    }
    void handle(const AssignmentExpression &expr) { visitReads(expr, *this); }
    void handle(const NamedValueExpression &expr) {
        if (!first)
            before.insert(&expr.symbol);
        checked |= first && &expr.symbol == result;
    }
};
} // namespace

// IEEE 1800-2023 21.3.4 and 21.3.8. $feof becomes true only after a read has
// met the end of the file, so the last round of this loop reads nothing. A loop
// that ends with the read for its next round does not use that data.
AdviceList inspectEndOfFile(const WhileLoopStatement &loop, const Report &report) {
    auto end = untilEnd(loop.cond);
    if (!end)
        return {};
    FileReads reads;
    loop.body.visit(reads);
    if (!reads.first || reads.checked || reads.primed || !reads.followed ||
        readsAhead(*reads.first))
        return {};
    bool tested = false;
    loop.cond.visitSymbolReferences(
        [&](const Expression &, const Symbol &symbol) { tested |= &symbol == reads.result; });
    if (tested)
        return {};
    auto site = invocationRange(*reads.first);
    return {{"KL-TB-045",
             site.start(),
             report.local("$feof becomes true only after a read reaches the end of the file, so "
                          "the last round uses data from a failed read. Check the result of the "
                          "read in the loop condition.",
                          "$feof は、読み出しがファイルの終わりに達した後で真になります。"
                          "そのため、最後の回は失敗した読み出しのデータを使います。"
                          "ループの条件で読み出しの戻り値を確認してください。"),
             {{"read", reads.first->getSubroutineName()}},
             {{invocationRange(*end).start(), report.local("loop condition", "ループの条件")}},
             site.end()}};
}

namespace {
// Clocks that a module toggles itself, their assignments at time 0 and the
// processes that wait for the edge that such an assignment can make.
struct StartupEdges : ModuleVisitor<StartupEdges> {
    using ModuleVisitor::handle;
    struct Start {
        SourceRange site;
        bool value;
    };
    std::set<const Symbol *> toggled;
    // Whether a call goes on without waiting. Each body is read once.
    std::map<const SubroutineSymbol *, bool> passes;
    std::map<const Symbol *, Start> starts;
    std::map<std::pair<const Symbol *, bool>, SourceRange> edges;

    static bool isClock(const ValueSymbol &signal) {
        auto var = signal.as_if<VariableSymbol>();
        return var && inModule(signal) && !var->getInitializer() && var->getType().isFourState() &&
               var->getType().isIntegral() && var->getType().getBitWidth() == 1;
    }

    // Only the statements before the first wait run at time 0.
    bool start(const Statement &stmt) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                if (!start(*item))
                    return false;
            return true;
        }
        if (auto block = stmt.as_if<BlockStatement>())
            return block->blockKind == StatementBlockKind::Sequential && start(block->body);
        auto line = stmt.as_if<ExpressionStatement>();
        auto assign = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
        if (!assign || assign->timingControl)
            return !suspends(stmt);
        auto signal = wholeSignal(assign->left());
        auto literal = withoutCasts(assign->right()).as_if<IntegerLiteral>();
        if (signal && isClock(*signal) && literal && !literal->getValue().hasUnknown())
            starts.try_emplace(signal, assign->sourceRange, bool(literal->getValue()[0]));
        return true;
    }

    void handle(const ProceduralBlockSymbol &block) {
        if (block.procedureKind == ProceduralBlockKind::Initial)
            start(block.getBody());
        firstWait(block.getBody());
        visitDefault(block);
    }

    // Record the edges that a process can wait for at time 0. Returns whether
    // the process goes on to the next statement without waiting.
    bool firstWait(const Statement &stmt) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                if (!firstWait(*item))
                    return false;
            return true;
        }
        if (auto block = stmt.as_if<BlockStatement>()) {
            if (block->blockKind == StatementBlockKind::Sequential)
                return firstWait(block->body);
            auto items = block->body.as_if<StatementList>();
            bool next = block->blockKind == StatementBlockKind::JoinNone;
            if (!items)
                return firstWait(block->body) || next;
            for (auto item : items->list)
                firstWait(*item);
            return next;
        }
        if (auto s = stmt.as_if<TimedStatement>()) {
            edge(s->timing);
            return false;
        }
        if (auto s = stmt.as_if<RepeatLoopStatement>())
            return firstWait(s->body);
        if (auto s = stmt.as_if<ForeverLoopStatement>())
            return firstWait(s->body);
        if (auto s = stmt.as_if<ForLoopStatement>())
            return firstWait(s->body);
        if (auto s = stmt.as_if<ConditionalStatement>()) {
            bool next = firstWait(s->ifTrue);
            return s->ifFalse ? firstWait(*s->ifFalse) || next : true;
        }
        if (auto line = stmt.as_if<ExpressionStatement>())
            if (auto call = line->expr.as_if<CallExpression>())
                if (auto task = std::get_if<const SubroutineSymbol *>(&call->subroutine)) {
                    // A recursive call of a task may wait. A function never does.
                    auto [it, first] = passes.try_emplace(*task, (*task)->subroutineKind ==
                                                                     SubroutineKind::Function);
                    if (first)
                        it->second = firstWait((*task)->getBody());
                    return it->second;
                }
        return !suspends(stmt);
    }
    void edge(const TimingControl &timing) {
        if (auto list = timing.as_if<EventListControl>())
            for (auto item : list->events)
                edge(*item);
        auto event = timing.as_if<SignalEventControl>();
        if (!event || event->iffCondition ||
            (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
            return;
        if (auto signal = wholeSignal(event->expr))
            edges.try_emplace({signal, event->edge == EdgeKind::PosEdge}, event->sourceRange);
    }
    void handle(const AssignmentExpression &expr) {
        auto flip = withoutCasts(expr.right()).as_if<UnaryExpression>();
        auto signal = wholeSignal(expr.left());
        if (signal && flip &&
            (flip->op == UnaryOperator::BitwiseNot || flip->op == UnaryOperator::LogicalNot) &&
            wholeSignal(flip->operand()) == signal)
            toggled.insert(signal);
        visitDefault(expr);
    }
};
} // namespace

// IEEE 1800-2023 9.4.2. A change from x to 0 is a negative edge and one from x
// to 1 a positive edge. An initializer in the declaration makes no event (6.8).
AdviceList inspectStartupEdge(const InstanceBodySymbol &body, const Report &report) {
    StartupEdges clocks;
    body.visit(clocks);
    AdviceList result;
    for (auto &[signal, first] : clocks.starts) {
        auto edge = clocks.edges.find({signal, first.value});
        if (!clocks.toggled.contains(signal) || edge == clocks.edges.end())
            continue;
        result.push_back(
            {"KL-TB-046",
             first.site.start(),
             report.local("The clock is x before this assignment, so the change can count as an "
                          "extra edge at time 0. Initialize the clock in its declaration.",
                          "この代入の前のクロックは x なので、時刻 0 の変化が余分なエッジとして"
                          "数えられることがあります。クロックは宣言で初期化してください。"),
             {{"clock", signal->name},
              {"value", first.value ? 1 : 0},
              {"edge", first.value ? "posedge" : "negedge"}},
             {{edge->second.start(),
               report.local("process that waits for the edge", "このエッジを待つ処理")},
              {signal->location, report.local("declaration without a value", "初期値のない宣言")}},
             first.site.end()});
    }
    return result;
}
} // namespace kl
