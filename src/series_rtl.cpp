// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "series_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/VariableSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryOperator;

const Symbol *signal(const Expression &expr) {
    if (expr.kind != ExpressionKind::NamedValue || !expr.type->isSimpleBitVector())
        return nullptr;
    auto s = expr.getSymbolReference();
    return s && (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net) ? s : nullptr;
}

std::optional<int32_t> number(const Expression &expr, const Symbol &scope) {
    EvalContext ctx(scope);
    auto val = expr.eval(ctx);
    if (!val.isInteger() || val.hasUnknown())
        return {};
    return val.integer().as<int32_t>();
}

// Index a packed vector in the source's numbering, including ascending ranges.
// Offset zero in a value always denotes the least significant (rightmost) bit.
using Bit = std::pair<const Symbol *, int32_t>;
std::optional<Bit> selected(const Expression &expr, unsigned offset) {
    auto base = &expr;
    if (auto elt = expr.as_if<ElementSelectExpression>()) {
        auto s = signal(elt->value());
        if (s && !offset) {
            auto i = number(elt->selector(), *s);
            if (i && elt->value().type->getFixedRange().containsPoint(*i))
                return Bit{s, *i};
        }
        return {};
    }
    if (auto part = expr.as_if<RangeSelectExpression>()) {
        base = &part->value();
        auto s = signal(*base);
        if (!s || part->getSelectionKind() != RangeSelectionKind::Simple)
            return {};
        auto i = number(part->right(), *s);
        auto range = base->type->getFixedRange();
        if (!i || !range.containsPoint(*i))
            return {};
        offset += range.translateIndex(*i);
    }
    auto s = signal(*base);
    if (!s || offset >= base->type->getBitWidth())
        return {};
    auto range = base->type->getFixedRange();
    return Bit{s,
               int32_t(range.right + (range.isDescending() ? int64_t(offset) : -int64_t(offset)))};
}

struct Edge {
    size_t to;
    SourceRange read;
    SourceLocation write;
};
struct Graph {
    std::map<Bit, size_t> index;
    std::vector<Bit> bits;
    std::vector<std::vector<Edge>> edges;

    // A bound parameter or expression may not yet have a cached constant.
    // Evaluate a mask once per assignment, including failed evaluations.
    std::map<const Expression *, ConstantValue> masks;
    const ConstantValue *mask(const Expression &expr, size_t from) {
        if (auto cached = expr.getConstant(); cached && cached->isInteger())
            return cached;
        if (signal(expr))
            return nullptr;
        auto [it, inserted] = masks.try_emplace(&expr);
        if (inserted) {
            EvalContext ctx(*bits[from].first);
            it->second = expr.eval(ctx);
        }
        return it->second.isInteger() ? &it->second : nullptr;
    }

    size_t vertex(Bit bit) {
        auto [entry, inserted] = index.emplace(bit, bits.size());
        if (inserted) {
            bits.push_back(bit);
            edges.emplace_back();
        }
        return entry->second;
    }

    // Keep the cost of bit expansion bounded on large generated buses.
    static constexpr unsigned maxWidth = 4096;
    unsigned budget = 0;
    void read(const Expression &expr, unsigned bit, size_t from, SourceLocation write) {
        if (!budget || !expr.type->isSimpleBitVector() || bit >= expr.type->getBitWidth())
            return;
        --budget;
        if (auto ref = selected(expr, bit)) {
            size_t to = vertex(*ref);
            edges[from].push_back({to, expr.sourceRange, write});
            return;
        }
        auto one = [&](const Expression &part, unsigned offset) {
            read(part, offset, from, write);
        };
        auto all = [&](const Expression &part) {
            auto width = part.type->getBitWidth();
            if (width <= maxWidth)
                for (unsigned i = 0; budget && i < width; ++i)
                    one(part, i);
        };
        if (auto conv = expr.as_if<ConversionExpression>()) {
            one(conv->operand(), bit);
        } else if (auto concat = expr.as_if<ConcatenationExpression>()) {
            auto operands = concat->operands();
            for (auto i = operands.rbegin(); i != operands.rend(); ++i) {
                auto width = (*i)->type->getBitWidth();
                if (bit < width) {
                    one(**i, bit);
                    return;
                }
                bit -= width;
            }
        } else if (auto rep = expr.as_if<ReplicationExpression>()) {
            if (auto width = rep->concat().type->getBitWidth())
                one(rep->concat(), bit % width);
        } else if (auto choice = expr.as_if<ConditionalExpression>()) {
            if (auto side = choice->knownSide())
                one(*side, bit);
        } else if (auto unary = expr.as_if<UnaryExpression>()) {
            if (unary->op == UnaryOperator::BitwiseNot || unary->op == UnaryOperator::Plus)
                one(unary->operand(), bit);
            else if (expr.type->getBitWidth() == 1)
                all(unary->operand());
        } else if (auto op = expr.as_if<BinaryExpression>()) {
            if (OpInfo::isBitwise(op->op)) {
                // A constant mask can cut what otherwise looks like a feedback path.
                for (auto part : {&op->left(), &op->right()}) {
                    auto v = mask(*part, from);
                    if (v && bit < v->integer().getBitWidth()) {
                        auto b = v->integer()[bit];
                        if (!b.isUnknown() && ((op->op == Op::BinaryAnd && !bool(b)) ||
                                               (op->op == Op::BinaryOr && bool(b))))
                            return;
                    }
                }
                one(op->left(), bit);
                one(op->right(), bit);
            } else if (op->op == Op::Add || op->op == Op::Subtract) {
                // Follow same-bit dependencies only. Carry and borrow propagation
                // depends on the other operand and can introduce false cycles.
                one(op->left(), bit);
                one(op->right(), bit);
            } else if (OpInfo::isShift(op->op)) {
                auto delta = number(op->right(), *bits[from].first);
                if (!delta || *delta < 0)
                    return;
                bool left = op->op == Op::LogicalShiftLeft || op->op == Op::ArithmeticShiftLeft;
                if (!left || unsigned(*delta) <= bit)
                    one(op->left(), left ? bit - *delta : bit + *delta);
            } else if (OpInfo::isComparison(op->op) || op->op == Op::LogicalAnd ||
                       op->op == Op::LogicalOr) {
                // In a wildcard comparison, X and Z on the right suppress
                // the corresponding input bits, even when they read the LHS.
                if (op->op == Op::WildcardEquality || op->op == Op::WildcardInequality) {
                    if (auto pattern = mask(op->right(), from)) {
                        auto &value = pattern->integer();
                        if (value.getBitWidth() <= maxWidth)
                            for (unsigned i = 0; budget && i < value.getBitWidth(); ++i)
                                if (!value[i].isUnknown())
                                    one(op->left(), i);
                        return;
                    }
                }
                if (op->op == Op::LogicalAnd || op->op == Op::LogicalOr) {
                    for (auto part : {&op->left(), &op->right()}) {
                        auto v = mask(*part, from);
                        if (v && (op->op == Op::LogicalAnd ? v->isFalse() : v->isTrue()))
                            return;
                    }
                }
                all(op->left());
                all(op->right());
            }
        }
    }

    void add(const AssignmentExpression &assign) {
        auto &lhs = assign.left();
        if (!lhs.type->isSimpleBitVector() || lhs.type->getBitWidth() > maxWidth)
            return;
        masks.clear();
        budget = 65536;
        for (unsigned i = 0; i < lhs.type->getBitWidth() && budget; ++i)
            if (auto driven = selected(lhs, i)) {
                if (auto net = driven->first->as_if<NetSymbol>(); net && net->getDelay())
                    return;
                read(assign.right(), i, vertex(*driven), lhs.sourceRange.start());
            }
    }

    // Iterative DFS keeps long chains off the C++ call stack. Visit vertices
    // in source order, and report one feedback bit per closing assignment.
    void findCycles(const Report &report, AdviceList &result) const {
        struct Frame {
            size_t node, next;
        };
        std::vector<Frame> stack;
        std::vector<size_t> depth(bits.size());
        std::set<SourceLocation> reported;
        auto enter = [&](size_t v) {
            stack.push_back({v, 0});
            depth[v] = stack.size();
        };
        for (size_t i = 0; i < bits.size(); ++i) {
            if (depth[i])
                continue;
            enter(i);
            while (!stack.empty()) {
                auto &[node, pos] = stack.back();
                if (pos == edges[node].size()) {
                    depth[node] = bits.size() + 1;
                    stack.pop_back();
                    continue;
                }
                auto &edge = edges[node][pos++];
                if (!depth[edge.to]) {
                    enter(edge.to);
                    continue;
                }
                if (depth[edge.to] > stack.size() || !reported.insert(edge.write).second)
                    continue;
                auto [s, index] = bits[edge.to];
                result.push_back(
                    {"KL-RTL-051",
                     edge.read.start(),
                     report.local("This continuous assignment feeds a bit back to itself. Check "
                                  "the selected bits and insert storage if feedback is intended.",
                                  "連続代入で同じビットに戻る組み合わせ経路があります。選択範囲を確"
                                  "認し、帰還が必要なら記憶素子を検討してください。"),
                     {{"signal", s->name},
                      {"bit", index},
                      {"cycleLength", stack.size() - depth[edge.to] + 1}},
                     {{edge.write, report.local("feedback assignment", "帰還する代入先")},
                      {s->location, report.local("signal declaration", "信号宣言")}},
                     edge.read.end()});
            }
        }
    }
};

const Symbol *scalar(const Expression &expr) {
    return expr.type->getBitWidth() == 1 ? signal(expr.unwrapImplicitConversions()) : nullptr;
}

// Match channel roles on the interface; inside the responder we use only
// resolved symbols, so local names may differ from those on the initiator.
struct Channel {
    const Symbol *request = nullptr;
    const Symbol *response = nullptr;
    const Expression *grant = nullptr;
};
using Channels = std::map<std::string, Channel>;

void connect(Channels &channels, std::string_view name, ArgumentDirection direction,
             const Symbol *actual, const Expression *input) {
    std::string key(name);
    for (auto &c : key)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    if (key.ends_with("_i") || key.ends_with("_o"))
        key.resize(key.size() - 2);
    static constexpr std::string_view suffixes[] = {"rvalid", "gnt", "grant", "req", "request"};
    for (auto suffix : suffixes) {
        if (!key.ends_with(suffix))
            continue;
        key.resize(key.size() - suffix.size());
        if (!key.empty() && !key.ends_with('_'))
            return;
        if (suffix == "req" || suffix == "request") {
            if (direction == ArgumentDirection::Out)
                channels[key].request = actual;
        } else if (direction == ArgumentDirection::In) {
            if (suffix == "rvalid")
                channels[key].response = actual;
            else
                channels[key].grant = input;
        }
        return;
    }
}

const Symbol *guard(const ConditionalStatement &stmt) {
    if (stmt.conditions.size() != 1 || stmt.conditions.front().pattern)
        return nullptr;
    return scalar(*stmt.conditions.front().expr);
}

struct Writes : ASTVisitor<Writes, VisitFlags::Expressions> {
    const Symbol *flag;
    const Symbol *valid;
    int expected;
    bool wroteFlag = false, wroteValid = false, invalid = false;
    const Expression *direct = nullptr;
    Writes(const Symbol *f, const Symbol *v, int e) : flag(f), valid(v), expected(e) {}
    void handle(const AssignmentExpression &expr) {
        auto s = scalar(expr.left());
        if (s != flag && s != valid)
            return;
        bool &seen = s == flag ? wroteFlag : wroteValid;
        if (seen || direct != &expr || !expr.isNonBlocking() || expr.timingControl ||
            expr.isCompound() || number(expr.right(), *s) != expected)
            invalid = true;
        seen = true;
    }
    bool in(const Statement &stmt) {
        auto list = sequenceBody(stmt).as_if<StatementList>();
        // On a pending cycle, require a pure bubble: the two clears only.
        // On an acceptance cycle the responder may also access memory.
        if (!list || (expected == 0 && list->list.size() != 2))
            return false;
        for (auto item : list->list) {
            auto line = sequenceBody(*item).as_if<ExpressionStatement>();
            direct = line ? &line->expr : nullptr;
            item->visit(*this);
        }
        return wroteFlag && wroteValid && !invalid;
    }
};

void responder(const InstanceBodySymbol &body, const Channel &channel, const Report &report,
               AdviceList &result) {
    auto [req, valid, grant] = channel;
    if (!req || !valid || req == valid || !grant ||
        (scalar(*grant) != req && number(*grant, body) != 1))
        return;
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (proc.isFromAssertion || (proc.procedureKind != ProceduralBlockKind::Always &&
                                     proc.procedureKind != ProceduralBlockKind::AlwaysFF))
            continue;
        auto timed = sequenceBody(proc.getBody()).as_if<TimedStatement>();
        auto event = timed ? timed->timing.as_if<SignalEventControl>() : nullptr;
        if (!event || event->iffCondition ||
            (event->edge != EdgeKind::PosEdge && event->edge != EdgeKind::NegEdge))
            continue;
        auto branch = sequenceBody(timed->stmt).as_if<ConditionalStatement>();
        // An optional outer reset branch may precede the busy and request branches.
        for (int level = 0; branch && branch->ifFalse && level < 2; ++level) {
            auto accept = sequenceBody(*branch->ifFalse).as_if<ConditionalStatement>();
            auto flag = guard(*branch);
            if (flag && flag != req && flag != valid && accept && guard(*accept) == req &&
                Writes(flag, valid, 0).in(branch->ifTrue) &&
                Writes(flag, valid, 1).in(accept->ifTrue)) {
                auto site = grant->unwrapImplicitConversions().sourceRange;
                result.push_back(
                    {"KL-RTL-052",
                     site.start(),
                     report.local(
                         "This port grants every request, but the pending branch skips the next "
                         "request. Check whether consecutive grants require consecutive responses.",
                         "要求を毎回受理しますが、処理中の分岐で次の要求を見落とします。連続受理に"
                         "対して連続応答が必要か確認してください。"),
                     {{"request", req->name},
                      {"responseValid", valid->name},
                      {"pending", flag->name}},
                     {{branch->conditions.front().expr->sourceRange.start(),
                       report.local("pending branch", "処理中の分岐")},
                      {accept->conditions.front().expr->sourceRange.start(),
                       report.local("request branch", "要求の分岐")}},
                     site.end()});
                break;
            }
            branch = accept;
        }
    }
}

void checkGrants(const InstanceBodySymbol &body, const Report &report, AdviceList &result) {
    // The W2 harness ties grant high on the child. Resolve the request output
    // and response input of that same instance, even when ports are renamed.
    for (auto &instance : body.membersOfType<InstanceSymbol>()) {
        if (!instance.isModule() || !instance.arrayPath.empty())
            continue;
        Channels channels;
        for (auto connection : instance.getPortConnections()) {
            auto port = connection->port.as_if<PortSymbol>();
            auto expr = connection->getExpression();
            if (!port || !expr || !port->getType().isSimpleBitVector() ||
                port->getType().getBitWidth() != 1)
                continue;
            auto assign = expr->as_if<AssignmentExpression>();
            connect(channels, port->name, port->direction, scalar(assign ? assign->left() : *expr),
                    expr);
        }
        for (auto &[_, ch] : channels)
            responder(body, ch, report, result);
    }

    Channels channels;
    std::map<const Symbol *, const Expression *> drivers;
    for (auto &assign : body.membersOfType<ContinuousAssignSymbol>()) {
        auto expr = assign.getAssignment().as_if<AssignmentExpression>();
        if (expr && !assign.getDelay() && scalar(expr->left()))
            drivers[scalar(expr->left())] = &expr->right();
    }
    for (auto symbol : body.getPortList()) {
        auto port = symbol->as_if<PortSymbol>();
        if (!port || !port->internalSymbol || !port->getType().isSimpleBitVector() ||
            port->getType().getBitWidth() != 1)
            continue;
        auto s = port->internalSymbol;
        auto it = drivers.find(s);
        if (port->direction == ArgumentDirection::In || port->direction == ArgumentDirection::Out)
            connect(channels, port->name,
                    port->direction == ArgumentDirection::In ? ArgumentDirection::Out
                                                             : ArgumentDirection::In,
                    s, it == drivers.end() ? nullptr : it->second);
    }
    for (auto &[_, ch] : channels)
        responder(body, ch, report, result);
}
} // namespace

AdviceList inspectSeriesRtl(const InstanceBodySymbol &body, const Report &report) {
    AdviceList result;
    if (report.opts.enabled("KL-RTL-051")) {
        Graph graph;
        for (auto &assign : body.membersOfType<ContinuousAssignSymbol>()) {
            auto expr = assign.getAssignment().as_if<AssignmentExpression>();
            if (expr && !assign.getDelay())
                graph.add(*expr);
        }
        graph.findCycles(report, result);
    }
    if (report.opts.enabled("KL-RTL-052"))
        checkGrants(body, report, result);
    return result;
}
} // namespace kl
