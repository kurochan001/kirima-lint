// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "cdc.h"
#include <algorithm>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
struct Path {
    const Symbol *source;
    std::optional<int32_t> bit;
    const Symbol *first;
    size_t depth;
};
using Paths = std::map<const Symbol *, Path>;

bool sameEdge(const ClockedWrite &a, const ClockedWrite &b) {
    return a.clock == b.clock && a.edge == b.edge;
}

// Seed a path only at a change of clock symbol. Propagate it through direct
// one-bit copies on the same sampling edge, retaining the original first FF.
// Each destination has one predecessor, so cycles cannot be reached from a seed.
Paths findPaths(const ClockedWrites &writes) {
    Paths paths;
    std::vector<const Symbol *> queue;
    std::multimap<const Symbol *, const Symbol *> next;
    for (const auto &[target, write] : writes) {
        if (write.assignment->left().type->getBitWidth() != 1)
            continue;
        auto rhs = &write.assignment->right().unwrapImplicitConversions();
        if (rhs->type->getBitWidth() != 1)
            continue;
        std::optional<int32_t> bit;
        if (auto select = rhs->as_if<ElementSelectExpression>()) {
            auto index = select->selector().getConstant();
            rhs = &select->value();
            if (!index || !index->isInteger() || index->hasUnknown() ||
                !rhs->type->isSimpleBitVector())
                continue;
            bit = index->integer().as<int32_t>();
            if (!bit || !rhs->type->getFixedRange().containsPoint(*bit))
                continue;
            // A one-bit vector and its sole bit are the same source.
            if (rhs->type->getBitWidth() == 1)
                bit.reset();
        }
        if (rhs->kind != ExpressionKind::NamedValue)
            continue;
        auto source = rhs->getSymbolReference();
        auto it = writes.find(source);
        if (it == writes.end() || source == write.clock)
            continue;
        const auto &previous = it->second;
        if (sameEdge(previous, write) && !bit) {
            next.emplace(source, target);
        } else if (previous.clock != write.clock) {
            auto &data = previous.assignment->right().unwrapImplicitConversions();
            EvalContext ctx(*source);
            if (data.eval(ctx) || data.kind == ExpressionKind::UnbasedUnsizedIntegerLiteral)
                continue;
            paths.emplace(target, Path{source, bit, target, 1});
            queue.push_back(target);
        }
    }
    for (size_t i = 0; i < queue.size(); ++i) {
        auto stage = queue[i];
        auto [begin, end] = next.equal_range(stage);
        for (auto it = begin; it != end; ++it) {
            auto path = paths.at(stage);
            ++path.depth;
            paths.emplace(it->second, path);
            queue.push_back(it->second);
        }
    }
    return paths;
}

const Symbol *operand(const Expression &expr) {
    auto value = &expr.unwrapImplicitConversions();
    if (auto unary = value->as_if<UnaryExpression>()) {
        if (unary->op != UnaryOperator::LogicalNot && unary->op != UnaryOperator::BitwiseNot)
            return nullptr;
        value = &unary->operand().unwrapImplicitConversions();
    }
    return value->kind == ExpressionKind::NamedValue ? value->getSymbolReference() : nullptr;
}

// One input of a join. A single AND or OR gate with a local signal may mask
// the synchronized output first.
struct Input {
    const Expression *value;
    const Symbol *output;
    const BinaryExpression *gate = nullptr;
    const Expression *control = nullptr;
};

std::optional<Input> joinInput(const Expression &expr, const Paths &paths) {
    if (auto output = operand(expr); paths.contains(output))
        return Input{&expr, output};
    auto gate = expr.unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!gate || (gate->op != BinaryOperator::BinaryAnd && gate->op != BinaryOperator::BinaryOr &&
                  gate->op != BinaryOperator::LogicalAnd && gate->op != BinaryOperator::LogicalOr))
        return {};
    for (auto [value, control] :
         {std::pair{&gate->left(), &gate->right()}, std::pair{&gate->right(), &gate->left()}}) {
        auto output = operand(*value), mask = operand(*control);
        // Two synchronized operands are a join of their own. Skip constants.
        if (paths.contains(output) && mask && !paths.contains(mask) &&
            (mask->kind == SymbolKind::Variable || mask->kind == SymbolKind::Net) &&
            mask->as<ValueSymbol>().getType().getBitWidth() == 1)
            return Input{value, output, gate, control};
    }
    return {};
}

std::optional<std::string_view> inversion(const Expression &input) {
    if (auto unary = input.unwrapImplicitConversions().as_if<UnaryExpression>())
        return unary->op == UnaryOperator::LogicalNot ? "!" : "~";
    return {};
}

Json describe(const Path &path, const Input &input) {
    Json data = {{"source", path.source->name},
                 {"firstStage", path.first->name},
                 {"output", input.output->name},
                 {"stages", path.depth}};
    if (path.bit)
        data["bit"] = *path.bit;
    if (auto mark = inversion(*input.value))
        data["inversion"] = *mark;
    if (input.gate) {
        auto &mask = data["mask"];
        mask = {{"operator", OpInfo::getText(input.gate->op)},
                {"signal", operand(*input.control)->name}};
        if (auto mark = inversion(*input.control))
            mask["inversion"] = *mark;
    }
    return data;
}

// Gate inputs are simple one-bit signals. Look through at most one
// continuous driver, with no inference through procedural logic or aliases.
struct Gate {
    SourceRange op;
    std::string_view text;
    std::vector<const Symbol *> inputs;
};

std::optional<Gate> gateOf(const Expression &expr, const InstanceBodySymbol &body,
                           const Context &ctx, const analysis::AnalysisManager &manager) {
    auto value = &expr.unwrapImplicitConversions();
    auto namedBit = [&](const Expression &e) -> const Symbol * {
        auto &v = e.unwrapImplicitConversions();
        if (v.kind != ExpressionKind::NamedValue || !v.type->isSimpleBitVector() ||
            v.type->getBitWidth() != 1)
            return nullptr;
        auto s = v.getSymbolReference();
        return s && s->getParentScope() == &body &&
                       (s->kind == SymbolKind::Variable || s->kind == SymbolKind::Net)
                   ? s
                   : nullptr;
    };
    if (auto signal = namedBit(*value)) {
        auto driver = continuousDriver(*signal, manager);
        if (!driver || !ctx.matchesRole(driver->sourceRange.start(), "rtl"))
            return {};
        value = &driver->unwrapImplicitConversions();
    }
    if (auto binary = value->as_if<BinaryExpression>()) {
        if (!OpInfo::isBitwise(binary->op) && binary->op != BinaryOperator::LogicalAnd &&
            binary->op != BinaryOperator::LogicalOr)
            return {};
        auto a = namedBit(binary->left()), b = namedBit(binary->right());
        if (a && b && a != b)
            return Gate{binary->opRange, OpInfo::getText(binary->op), {a, b}};
    }
    if (auto unary = value->as_if<UnaryExpression>()) {
        auto s = namedBit(unary->operand());
        if (s && (unary->op == UnaryOperator::LogicalNot || unary->op == UnaryOperator::BitwiseNot))
            return Gate{unary->opRange, unary->op == UnaryOperator::LogicalNot ? "!" : "~", {s}};
    }
    return {};
}

using Outputs = std::vector<const Symbol *>;

struct StageChecks {
    AdviceList &result;
    const Report &report;
    const ClockedWrites &writes;
    const Paths &paths;

    void emit(const char *id, const Symbol *first, const Outputs &outputs, const Symbol *source,
              std::string message, const Gate *gate = nullptr) const {
        auto &src = writes.at(source);
        auto &dst = writes.at(first);
        auto range = [&](const Symbol *s) { return writes.at(s).assignment->left().sourceRange; };
        bool before = std::string_view(id) == "KL-RTL-024";
        auto site = gate ? gate->op : range(outputs.size() > 1 ? first : outputs.front());
        Advice item{id,
                    site.start(),
                    std::move(message),
                    {{"source", source->name},
                     {"sourceClock", src.clock->name},
                     {"sourceEdge", src.edge},
                     {"destinationClock", dst.clock->name},
                     {"destinationEdge", dst.edge},
                     {"firstStage", first->name},
                     {"outputEdge", writes.at(outputs.front()).edge}},
                    {{range(source).start(), report.local("source register", "送信元 FF")}},
                    site.end()};
        if (before) {
            item.related.emplace_back(range(gate->inputs.back()).start(),
                                      report.local("other source register", "もう一方の送信元 FF"));
        } else if (auto bit = paths.at(first).bit)
            item.evidence["bit"] = *bit;
        if (gate) {
            item.evidence["operator"] = gate->text;
            for (auto s : gate->inputs)
                item.evidence["inputs"].push_back(s->name);
        }
        if (site.start() != range(first).start())
            item.related.emplace_back(range(first).start(),
                                      report.local("first stage", "受信初段"));
        for (auto s : outputs) {
            item.evidence["outputs"].push_back(s->name);
            if (site.start() != range(s).start())
                item.related.emplace_back(range(s).start(),
                                          report.local("next register", "次段 FF"));
        }
        result.push_back(std::move(item));
    }

    void run(const InstanceBodySymbol &body, const Context &ctx,
             const analysis::AnalysisManager &manager) const {
        const auto &opts = report.opts;
        std::map<const Symbol *, Outputs> followers;
        for (auto &[target, write] : writes) {
            if (write.assignment->left().type->getBitWidth() != 1)
                continue;
            auto &rhs = write.assignment->right().unwrapImplicitConversions();
            if (rhs.kind != ExpressionKind::NamedValue || rhs.type->getBitWidth() != 1)
                continue;
            auto first = rhs.getSymbolReference();
            auto it = writes.find(first);
            if (it == writes.end() || first == target || it->second.clock != write.clock)
                continue;
            if (sameEdge(it->second, write)) {
                followers[first].push_back(target);
            } else if (opts.enabled("KL-RTL-023")) {
                auto path = paths.find(first);
                if (path != paths.end() && path->second.depth == 1)
                    emit(
                        "KL-RTL-023", first, {target}, path->second.source,
                        report.local(
                            "Possible CDC synchronizer with opposite sampling edges. Check how "
                            "the clock duty cycle affects the first stage's settling time.",
                            "CDC の受信初段と次段が逆のエッジで動作します。クロックのデューティ比を"
                            "踏まえ、初段が安定するまでの時間を確認してください。"));
            }
        }
        for (auto &[first, outputs] : followers) {
            // Source locations can be shared by macros. Names are unique within this module.
            std::sort(outputs.begin(), outputs.end(),
                      [](auto a, auto b) { return a->name < b->name; });
            auto it = paths.find(first);
            if (opts.enabled("KL-RTL-021") && outputs.size() > 1 && it != paths.end() &&
                it->second.depth == 1)
                emit("KL-RTL-021", first, outputs, it->second.source,
                     report.local(
                         "CDC first-stage fanout. Multiple registers sample the same first stage. "
                         "Check whether fanout can start after a shared second stage.",
                         "CDC の受信初段が複数の次段 FF を直接駆動します。共通の 2 段目を"
                         "通してから分岐できるか確認してください。"));
        }
        if (!opts.enabled("KL-RTL-022") && !opts.enabled("KL-RTL-024"))
            return;
        for (auto &[target, write] : writes) {
            if (write.assignment->left().type->getBitWidth() != 1)
                continue;
            auto gate = gateOf(write.assignment->right(), body, ctx, manager);
            if (!gate)
                continue;
            if (opts.enabled("KL-RTL-022")) {
                for (auto first : gate->inputs) {
                    auto path = paths.find(first);
                    if (first == target || path == paths.end() || path->second.depth != 1 ||
                        !sameEdge(writes.at(first), write))
                        continue;
                    emit("KL-RTL-022", first, {target}, path->second.source,
                         report.local("Logic lies between a CDC first stage and the next register. "
                                      "Check whether this operation can follow synchronization.",
                                      "CDC の受信初段と次段 FF の間に組み合わせ論理があります。"
                                      "同期化を終えてから演算できるか確認してください。"),
                         &*gate);
                }
            }
            if (!opts.enabled("KL-RTL-024") || gate->inputs.size() != 2 ||
                !followers.contains(target))
                continue;
            auto a = writes.find(gate->inputs[0]), b = writes.find(gate->inputs[1]);
            if (a == writes.end() || b == writes.end() || !sameEdge(a->second, b->second) ||
                a->second.clock == write.clock)
                continue;
            emit(
                "KL-RTL-024", target, followers.at(target), a->first,
                report.local(
                    "Two source registers feed logic just before a possible CDC synchronizer. "
                    "Check for transient pulses and consider registering the result at the source.",
                    "送信側の 2 本の FF を組み合わせた結果が CDC の受信初段に直接入ります。"
                    "短いパルスの有無と、送信側で演算結果をレジスタに保持できるかを確認してください"
                    "。"),
                &*gate);
        }
    }
};

struct Joins : ASTVisitor<Joins, VisitFlags::AllGood> {
    AdviceList &result;
    const Report &report;
    const ClockedWrites &writes;
    const Paths &paths;

    // Verification expressions and system task arguments are not logic joins.
    void handle(const ImmediateAssertionStatement &) {}
    void handle(const ConcurrentAssertionStatement &) {}
    void handle(const CallExpression &) {}
    void handle(const BinaryExpression &expr) {
        visitDefault(expr);
        if (!OpInfo::isBitwise(expr.op) && !OpInfo::isComparison(expr.op) &&
            expr.op != BinaryOperator::LogicalAnd && expr.op != BinaryOperator::LogicalOr)
            return;
        auto a = joinInput(expr.left(), paths);
        auto b = joinInput(expr.right(), paths);
        // Masks on both sides often select one of the two signals, as in
        // (sel & a) | (~sel & b), so the signals never meet.
        if (!a || !b || (a->gate && b->gate))
            return;
        auto &left = paths.at(a->output);
        auto &right = paths.at(b->output);
        if (left.depth < 2 || right.depth < 2 || left.first == right.first)
            return;
        auto &sender = writes.at(left.source);
        auto &receiver = writes.at(a->output);
        if (!sameEdge(sender, writes.at(right.source)) || !sameEdge(receiver, writes.at(b->output)))
            return;

        bool single = left.source == right.source && left.bit == right.bit;
        auto id = single ? "KL-RTL-019" : "KL-RTL-020";
        if (!report.opts.enabled(id) || (single && (a->gate || b->gate)))
            return;
        auto message =
            single
                ? report.local("Possible single-source CDC reconvergence. Two synchronizers sample "
                               "the same signal independently. Check whether one synchronized "
                               "output can feed both uses.",
                               "単一信号の CDC リコンバージェンス（再収束）の候補です。同じ信号を"
                               "別々の FF 列で同期化しています。同期化を 1 回にまとめ、"
                               "その出力を分岐できるか確認してください。")
                : report.local(
                      "Possible multi-source CDC reconvergence. Independently synchronized "
                      "signals meet here. Check whether the logic tolerates their updates "
                      "arriving on different cycles.",
                      "複数信号の CDC リコンバージェンス（再収束）の候補です。"
                      "別々に同期化した信号がここで合流します。受信サイクルが"
                      "ずれても正しく動作するか確認してください。");
        auto site = [&](const Symbol *reg) {
            return writes.at(reg).assignment->left().sourceRange.start();
        };
        Advice item{
            id,
            expr.opRange.start(),
            std::move(message),
            {{"operator", OpInfo::getText(expr.op)},
             {"sourceClock", sender.clock->name},
             {"sourceEdge", sender.edge},
             {"destinationClock", receiver.clock->name},
             {"destinationEdge", receiver.edge},
             {"left", describe(left, *a)},
             {"right", describe(right, *b)}},
            {{site(left.source), report.local("left source register", "左辺の送信元 FF")},
             {site(left.first), report.local("left first stage", "左辺の同期化初段")},
             {site(a->output), report.local("left synchronized output", "左辺の同期化出力")}},
            expr.opRange.end()};
        if (left.source != right.source)
            item.related.emplace_back(site(right.source),
                                      report.local("right source register", "右辺の送信元 FF"));
        item.related.emplace_back(site(right.first),
                                  report.local("right first stage", "右辺の同期化初段"));
        item.related.emplace_back(site(b->output),
                                  report.local("right synchronized output", "右辺の同期化出力"));
        if (auto gate = a->gate ? a->gate : b->gate)
            item.related.emplace_back(gate->opRange.start(), report.local("mask", "マスク"));
        result.push_back(std::move(item));
    }
};
} // namespace

void inspectCdc(AdviceList &result, const InstanceBodySymbol &body, const Context &ctx,
                const ClockedWrites &writes, const analysis::AnalysisManager &manager) {
    auto paths = findPaths(writes);
    const auto &opts = ctx.report.opts;
    if (opts.enabled("KL-RTL-021") || opts.enabled("KL-RTL-022") || opts.enabled("KL-RTL-023") ||
        opts.enabled("KL-RTL-024"))
        StageChecks{result, ctx.report, writes, paths}.run(body, ctx, manager);
    if (!opts.enabled("KL-RTL-019") && !opts.enabled("KL-RTL-020"))
        return;
    if (paths.size() < 4) // Two independent chains of at least two FFs each.
        return;
    Joins joins{{}, result, ctx.report, writes, paths};
    for (const auto &assign : body.membersOfType<ContinuousAssignSymbol>())
        assign.getAssignment().visit(joins);
    for (const auto &net : body.membersOfType<NetSymbol>())
        if (auto init = net.getInitializer())
            init->visit(joins);
    for (const auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        auto kind = proc.procedureKind;
        if (!proc.isFromAssertion &&
            (kind == ProceduralBlockKind::AlwaysComb || kind == ProceduralBlockKind::AlwaysFF ||
             kind == ProceduralBlockKind::Always))
            proc.getBody().visit(joins);
    }
}
} // namespace kl
