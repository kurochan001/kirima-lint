// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "cdc.h"
#include "evaluated.h"
#include "verification.h"
#include <algorithm>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/ValuePath.h>
#include <slang/ast/symbols/PortSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const Symbol *named(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    if (v.kind != ExpressionKind::NamedValue || !v.type->isSimpleBitVector())
        return nullptr;
    auto s = v.getSymbolReference();
    return s && (s->kind == SymbolKind::Net || s->kind == SymbolKind::Variable) ? s : nullptr;
}

struct Edge {
    const Symbol *clock;
    EdgeKind kind;
    bool operator==(const Edge &) const = default;
    std::string text() const {
        return std::string(kind == EdgeKind::PosEdge ? "posedge " : "negedge ") +
               std::string(clock->name);
    }
};

// Map a child's *direct* inputs back to parent symbols. A canonical body can
// be shared by different instances, so match its ports by external name.
using Connections = std::map<const Symbol *, const Symbol *>;
const Symbol *mapped(const Symbol *s, const Connections *ports) {
    if (!ports)
        return s;
    auto it = ports->find(s);
    return it != ports->end() ? it->second : nullptr;
}

std::optional<Edge> edgeOf(const TimingControl &timing, const Connections *ports = nullptr) {
    auto event = timing.as_if<SignalEventControl>();
    if (!event || event->iffCondition ||
        (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
        return {};
    auto clock = mapped(named(event->expr), ports);
    if (!clock || clock->as<ValueSymbol>().getType().getBitWidth() != 1)
        return {};
    return Edge{clock, event->edge};
}

std::optional<int32_t> integer(const Expression &expr, const Symbol &scope) {
    EvalContext ctx(scope);
    auto value = expr.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer().as<int32_t>();
}

bool resetName(std::string_view name) {
    std::string lower(name);
    for (char &c : lower)
        if ('A' <= c && c <= 'Z')
            c += 'a' - 'A';
    return lower.find("reset") != std::string::npos || lower.starts_with("rst") ||
           lower.starts_with("arst") || lower.starts_with("srst") ||
           lower.find("_rst") != std::string::npos;
}

struct Guard {
    const Symbol *reset;
    bool low;
    SourceLocation site;
};

// Check the polarity actually used in the guard, independent of the suffix.
std::optional<Guard> guardOf(const Statement &stmt, const Connections *ports) {
    auto branch = sequenceBody(stmt).as_if<ConditionalStatement>();
    if (!branch || branch->conditions.size() != 1 || branch->conditions.front().pattern)
        return {};
    auto expr = &branch->conditions.front().expr->unwrapImplicitConversions();
    bool low = false;
    if (auto neg = expr->as_if<UnaryExpression>()) {
        if (neg->op != UnaryOperator::LogicalNot && neg->op != UnaryOperator::BitwiseNot)
            return {};
        low = true;
        expr = &neg->operand();
    } else if (auto binary = expr->as_if<BinaryExpression>()) {
        if (binary->op != BinaryOperator::Equality && binary->op != BinaryOperator::Inequality)
            return {};
        expr = &binary->left();
        auto other = &binary->right();
        if (!named(*expr))
            std::swap(expr, other);
        auto signal = named(*expr);
        if (!signal)
            return {};
        auto bit = integer(*other, *signal);
        if (!bit || (*bit != 0 && *bit != 1))
            return {};
        low = (*bit == 0) == (binary->op == BinaryOperator::Equality);
    }
    auto local = named(*expr);
    auto reset = mapped(local, ports);
    if (!reset || reset->as<ValueSymbol>().getType().getBitWidth() != 1 ||
        (!resetName(reset->name) && !resetName(local->name)))
        return {};
    return Guard{reset, low, expr->sourceRange.start()};
}

struct Write {
    const Symbol *target;
    SourceRange range;
};

// The bits that one expression reads, counted from the least significant bit.
struct Read {
    const Symbol *signal;
    SourceLocation site;
    std::pair<uint64_t, uint64_t> bits;
};

// A signal or a constant selection from it.
std::optional<Read> directRead(const Expression &expr) {
    if (auto s = named(expr))
        return Read{
            s, expr.sourceRange.start(), {0, s->as<ValueSymbol>().getType().getBitWidth() - 1}};
    const Expression *base = nullptr;
    if (auto element = expr.as_if<ElementSelectExpression>())
        base = &element->value();
    else if (auto range = expr.as_if<RangeSelectExpression>())
        base = &range->value();
    auto s = base ? named(*base) : nullptr;
    if (!s)
        return {};
    EvalContext ctx(*s);
    ValuePath path(expr, ctx);
    if (!path.isFullyStatic())
        return {};
    return Read{s, base->sourceRange.start(), path.lspBounds};
}

struct Accesses : ASTVisitor<Accesses, VisitFlags::Expressions | VisitFlags::Statements> {
    std::vector<Read> reads;
    std::vector<Write> writes;
    bool suspended = false;
    void handle(const NamedValueExpression &expr) {
        if (auto read = directRead(expr))
            reads.push_back(*read);
    }
    template <typename T>
        requires(IsAnyOf<T, ElementSelectExpression, RangeSelectExpression>)
    void handle(const T &expr) {
        if (auto read = directRead(expr))
            reads.push_back(*read);
        else
            visitDefault(expr);
    }
    void handle(const CallExpression &call) { visitEvaluated(call, *this); }
    void handle(const AssignmentExpression &expr) {
        if (expr.timingControl) {
            suspended = true;
            return;
        }
        if (expr.isLValueArg())
            return;
        if (auto target = named(expr.left()); target && expr.isBlocking())
            writes.push_back({target, expr.left().sourceRange});
        expr.right().visit(*this);
    }
    void handle(const UnaryExpression &expr) {
        if (auto target = named(expr.operand()); target && OpInfo::isLValue(expr.op))
            writes.push_back({target, expr.operand().sourceRange});
        visitDefault(expr);
    }
    void handle(const ConditionalExpression &expr) {
        if (auto chosen = expr.knownSide())
            chosen->visit(*this);
        else
            visitDefault(expr);
    }
    void handle(const ConditionalStatement &branch) {
        if (branch.conditions.size() == 1 && !branch.conditions.front().pattern) {
            if (auto c = branch.conditions.front().expr->getConstant(); c && !c->bad()) {
                if (c->isTrue())
                    branch.ifTrue.visit(*this);
                else if (branch.ifFalse)
                    branch.ifFalse->visit(*this);
                return;
            }
        }
        visitDefault(branch);
    }
    void handle(const TimedStatement &) { suspended = true; }
    void handle(const WaitStatement &) { suspended = true; }
};

struct Process {
    const ProceduralBlockSymbol *block;
    Edge edge;
    std::optional<Guard> guard;
    Accesses access;
};

void collect(const InstanceBodySymbol &body, const Connections *ports, bool race,
             std::vector<Process> &processes) {
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::Always &&
                                     proc.procedureKind != ProceduralBlockKind::AlwaysFF))
            continue;
        auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
        if (!timed)
            continue;
        auto guard = guardOf(timed->stmt, ports);
        auto event = edgeOf(timed->timing, ports);
        if (auto list = timed->timing.as_if<EventListControl>();
            list && guard && list->events.size() == 2) {
            for (size_t i = 0; i < 2; ++i) {
                auto reset = edgeOf(*list->events[i], ports);
                if (reset && reset->clock == guard->reset &&
                    (reset->kind == EdgeKind::NegEdge) == guard->low)
                    event = edgeOf(*list->events[1 - i], ports);
            }
        }
        if (!event || (!race && !guard))
            continue;
        Process sample{&proc, *event, guard, {}};
        if (race) {
            timed->stmt.visit(sample.access);
            if (sample.access.suspended) {
                // A delay later in the body cannot change when the outer
                // reset guard is sampled, even if both checks are enabled.
                sample.access.reads.clear();
                sample.access.writes.clear();
            }
            if (ports) {
                sample.access.writes.clear();
                for (auto &read : sample.access.reads)
                    read.signal = mapped(read.signal, ports);
            }
        }
        processes.push_back(std::move(sample));
    }
}

Connections inputs(const InstanceSymbol &instance, const InstanceBodySymbol &child) {
    std::map<std::string_view, const Symbol *> ports;
    for (auto member : child.getPortList())
        if (auto port = member->as_if<PortSymbol>();
            port && port->internalSymbol && port->direction == ArgumentDirection::In)
            ports.emplace(port->name, port->internalSymbol);
    Connections result;
    for (auto conn : instance.getPortConnections()) {
        auto port = ports.find(conn->port.name);
        if (port == ports.end())
            continue;
        if (auto expr = conn->getExpression())
            if (auto actual = named(*expr);
                actual && actual->as<ValueSymbol>().getType().getBitWidth() ==
                              port->second->as<ValueSymbol>().getType().getBitWidth())
                result.emplace(port->second, actual);
    }
    return result;
}

// Collect only the operands that supply the given bits of an expression.
// Anything but a concatenation or a plain copy can mix its inputs.
void readBits(const Expression &expr, std::pair<uint64_t, uint64_t> bits, Accesses &access) {
    if (auto cast = expr.as_if<ConversionExpression>();
        cast && cast->isImplicit() && cast->operand().type->isIntegral() &&
        bits.second < cast->operand().type->getBitWidth()) {
        readBits(cast->operand(), bits, access);
    } else if (auto join = expr.as_if<ConcatenationExpression>();
               join && join->type->isIntegral()) {
        uint64_t low = join->type->getBitWidth();
        for (auto operand : join->operands()) {
            const uint64_t width = operand->type->isIntegral() ? operand->type->getBitWidth() : 0;
            low -= width;
            if (width && bits.first < low + width && low <= bits.second)
                readBits(
                    *operand,
                    {std::max(bits.first, low) - low, std::min(bits.second, low + width - 1) - low},
                    access);
        }
    } else if (auto read =
                   expr.kind == ExpressionKind::Conversion ? std::nullopt : directRead(expr)) {
        read->bits = {read->bits.first + bits.first, read->bits.first + bits.second};
        access.reads.push_back(*read);
    } else
        expr.visit(access);
}

// Follow up to three undelayed continuous assignments, including net
// declaration assignments. Do not count direct procedural copies (KL-RTL-012).
struct Dependencies {
    const analysis::AnalysisManager &manager;
    std::map<std::tuple<const Symbol *, uint64_t, uint64_t>, Accesses> sources;

    SourceLocation find(const Read &read, const Symbol *origin, size_t &budget,
                        unsigned depth = 0) {
        auto signal = read.signal;
        if (!signal || signal == origin || depth == 3 || !budget)
            return {};
        auto [entry, added] = sources.try_emplace({signal, read.bits.first, read.bits.second});
        if (added) {
            auto driver = continuousDriver(*signal, manager);
            if (driver) {
                EvalContext ctx(*signal);
                if (!driver->eval(ctx))
                    readBits(*driver, read.bits, entry->second);
            }
        }
        for (const auto &source : entry->second.reads) {
            if (!budget)
                break;
            --budget;
            if (source.signal == origin)
                return source.site;
            if (auto next = find(source, origin, budget, depth + 1))
                return next;
        }
        return {};
    }
};

// IEEE 1800-2023 4.4 and 4.7. A blocking write and the consumer compete
// in the same region. Report one concrete path per source assignment.
void checkWrites(const std::vector<Process> &processes, const InstanceBodySymbol &body,
                 const Report &report, const analysis::AnalysisManager &manager,
                 AdviceList &result) {
    Dependencies deps{manager, {}};
    for (auto &proc : processes) {
        for (auto [signal, range] : proc.access.writes) {
            if (signal->getParentScope() != &body || signal == proc.edge.clock)
                continue;
            bool found = false;
            for (auto &other : processes) {
                if (other.block == proc.block || other.edge != proc.edge)
                    continue;
                for (const auto &sample : other.access.reads) {
                    // Wide generated control expressions can share many paths.
                    size_t budget = 1024;
                    auto path = deps.find(sample, signal, budget);
                    if (!path)
                        continue;
                    result.push_back(
                        {"KL-TB-021",
                         range.start(),
                         report.local("A blocking update feeds a continuous assignment sampled on "
                                      "the same edge by another process. Use a nonblocking update "
                                      "or drive the stimulus away from that edge.",
                                      "ブロッキング代入の結果が連続代入を経て同じエッジで別の処理に"
                                      "読み取られます。ノンブロッキング代入か、サンプリングと異なる"
                                      "時点での駆動を検討してください。"),
                         {{"edge", proc.edge.text()},
                          {"variable", signal->name},
                          {"sampled", sample.signal->name}},
                         {{path, report.local("continuous assignment", "連続代入")},
                          {sample.site, report.local("same-edge read", "同じエッジでの読み出し")}},
                         range.end()});
                    found = true;
                    break;
                }
                if (found)
                    break;
            }
        }
    }
}

// Look for an initial process assigning immediately after an edge wait,
// including a constant positive repeat of a bare event control.
void checkRelease(const Statement &statement, const std::vector<Process> &processes,
                  const ProceduralBlockSymbol &proc, const Report &report, AdviceList &result) {
    const auto &body = sequenceBody(statement);
    auto list = body.as_if<StatementList>();
    const Statement *single = &body;
    auto items = list ? list->list : std::span<const Statement *const>(&single, 1);
    for (size_t i = 0; i < items.size(); ++i) {
        auto wait = &sequenceBody(*items[i]);
        bool repeated = false;
        if (auto loop = wait->as_if<RepeatLoopStatement>()) {
            if (integer(loop->count, proc).value_or(0) <= 0)
                continue;
            repeated = true;
            wait = &sequenceBody(loop->body);
        }
        auto timed = wait->as_if<TimedStatement>();
        auto edge = timed ? edgeOf(timed->timing) : std::nullopt;
        if (!edge)
            continue;
        auto update = &sequenceBody(timed->stmt);
        if (update->kind == StatementKind::Empty && i + 1 < items.size())
            update = &sequenceBody(*items[i + 1]);
        else if (repeated)
            continue;
        auto line = update->as_if<ExpressionStatement>();
        auto assign = line ? line->expr.as_if<AssignmentExpression>() : nullptr;
        if (!assign || assign->isCompound() || assign->timingControl || !assign->isBlocking())
            continue;
        auto reset = named(assign->left());
        if (!reset || reset == edge->clock)
            continue;
        auto level = integer(assign->right(), proc);
        if (!level)
            continue;
        for (auto &reader : processes) {
            if (reader.edge != *edge || !reader.guard || reader.guard->reset != reset ||
                *level != int(reader.guard->low))
                continue;
            auto range = assign->left().sourceRange;
            result.push_back(
                {"KL-TB-023",
                 range.start(),
                 report.local("Blocking reset release coincides with a sampling edge. "
                              "Schedule release on a different edge or after sampling.",
                              "リセット解除のブロッキング代入とサンプリングが同じエッジで"
                              "競合します。別のエッジかサンプリング後に解除してください。"),
                 {{"edge", edge->text()}, {"reset", reset->name}, {"activeLow", reader.guard->low}},
                 {{timed->timing.sourceRange.start(), report.local("edge wait", "エッジ待ち")},
                  {reader.guard->site, report.local("reset sampled here", "リセットの判定")}},
                 range.end()});
            break;
        }
    }
}
} // namespace

AdviceList inspectVerificationEdges(const InstanceBodySymbol &body, const Report &report,
                                    const analysis::AnalysisManager &manager) {
    bool race = report.opts.enabled("KL-TB-021");
    bool release = report.opts.enabled("KL-TB-023");
    AdviceList result;
    std::vector<Process> processes;
    collect(body, nullptr, race, processes);
    bool writes = race && std::any_of(processes.begin(), processes.end(),
                                      [](const auto &p) { return !p.access.writes.empty(); });
    if (!writes && !release)
        return {};
    for (auto &instance : body.membersOfType<InstanceSymbol>()) {
        if (!instance.isModule() || !instance.arrayPath.empty())
            continue;
        auto &child = instance.getCanonicalBody() ? *instance.getCanonicalBody() : instance.body;
        auto ports = inputs(instance, child);
        if (!ports.empty())
            collect(child, &ports, writes, processes);
    }
    if (writes)
        checkWrites(processes, body, report, manager, result);
    if (release)
        for (auto &proc : body.membersOfType<ProceduralBlockSymbol>())
            if (proc.procedureKind == ProceduralBlockKind::Initial && !proc.isFromAssertion)
                checkRelease(proc.getBody(), processes, proc, report, result);
    return result;
}
} // namespace kl
