// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "handbook.h"
#include <algorithm>
#include <slang/ast/HierarchicalReference.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
using Op = BinaryAssertionOperator;
using Repeat = SequenceRepetition::Kind;

// Look through the clock, disable iff and a named property or sequence.
const AssertionExpr &unwrapped(const AssertionExpr &spec) {
    auto expr = &spec;
    while (true) {
        if (auto clocked = expr->as_if<ClockingAssertionExpr>())
            expr = &clocked->expr;
        else if (auto disable = expr->as_if<DisableIffAssertionExpr>())
            expr = &disable->expr;
        else {
            auto simple = expr->as_if<SimpleAssertionExpr>();
            auto named = simple && !simple->repetition
                             ? simple->expr.as_if<AssertionInstanceExpression>()
                             : nullptr;
            if (!named)
                return *expr;
            expr = &named->body;
        }
    }
}

const std::optional<SequenceRepetition> *repetitionOf(const AssertionExpr &expr) {
    if (auto simple = expr.as_if<SimpleAssertionExpr>())
        return &simple->repetition;
    if (auto match = expr.as_if<SequenceWithMatchExpr>())
        return &match->repetition;
    return nullptr;
}

bool variable(const SequenceRange &range) { return !range.max || *range.max != range.min; }

// The repetition of one element whose number of cycles is not fixed.
std::optional<Repeat> openRepeat(const AssertionExpr &expr) {
    auto repetition = repetitionOf(unwrapped(expr));
    if (!repetition || !*repetition)
        return {};
    auto &value = **repetition;
    if (value.kind == Repeat::Consecutive && !variable(value.range))
        return {};
    return value.kind;
}

bool capturesLocal(const AssertionExpr &expr) {
    auto &value = unwrapped(expr);
    if (auto chain = value.as_if<SequenceConcatExpr>())
        return std::any_of(chain->elements.begin(), chain->elements.end(),
                           [](auto &element) { return capturesLocal(*element.sequence); });
    if (auto match = value.as_if<SequenceWithMatchExpr>())
        for (auto item : match->matchItems)
            if (item->kind == ExpressionKind::Assignment)
                return true;
    return false;
}

struct Form {
    std::string_view name;
    std::string_view versions;
    SourceRange site;
};

SourceRange rangeOf(const AssertionExpr &expr) {
    return expr.syntax ? expr.syntax->sourceRange() : SourceRange();
}

// Only the forms measured with both releases are listed. The traces, expected
// results and recorded differences are in docs/EVALUATION.
std::optional<Form> antecedentForm(const AssertionExpr &expr) {
    auto chain = unwrapped(expr).as_if<SequenceConcatExpr>();
    if (!chain)
        return {};
    // The captured value is right one cycle later. After two or more cycles it
    // follows the source signal instead of keeping the captured sample.
    bool captured = false;
    uint32_t cycles = 0;
    for (auto &element : chain->elements) {
        if (captured) {
            cycles += element.delay.min;
            if (cycles > 1 || variable(element.delay) || openRepeat(*element.sequence))
                return Form{"capturedValue", "5.052, 5.054", rangeOf(*element.sequence)};
        }
        captured |= capturesLocal(*element.sequence);
    }
    if (!captured)
        for (auto &element : chain->elements)
            if (element.delay.max && variable(element.delay))
                return Form{"antecedentDelayRange", "5.052", element.delayRange};
    return {};
}

std::optional<Form> consequentForm(const AssertionExpr &expr) {
    auto value = &unwrapped(expr);
    if (auto strength = value->as_if<StrongWeakAssertionExpr>())
        value = &unwrapped(strength->expr);
    if (auto binary = value->as_if<BinaryAssertionExpr>()) {
        if (binary->op != Op::Throughout || openRepeat(binary->right) != Repeat::GoTo)
            return {};
        return Form{"throughoutGoto", "5.052, 5.054", rangeOf(binary->right)};
    }
    auto chain = value->as_if<SequenceConcatExpr>();
    if (!chain)
        return {};
    for (size_t i = 0; i + 1 < chain->elements.size(); ++i) {
        auto &element = chain->elements[i];
        if (auto kind = openRepeat(*element.sequence); kind && *kind != Repeat::Nonconsecutive)
            return Form{*kind == Repeat::Consecutive ? "consequentRepetition" : "consequentGoto",
                        "5.052, 5.054", rangeOf(*element.sequence)};
        // 5.054 rejects a bounded delay range here with an error.
        if (element.delay.max && variable(element.delay))
            return Form{"consequentDelayRange", "5.052", element.delayRange};
    }
    return {};
}
} // namespace

AdviceList inspectVerilatorSequence(const ConcurrentAssertionStatement &stmt,
                                    const Report &report) {
    if (stmt.assertionKind != AssertionKind::Assert)
        return {};
    auto implication = unwrapped(stmt.propertySpec).as_if<BinaryAssertionExpr>();
    if (!implication || (implication->op != Op::OverlappedImplication &&
                         implication->op != Op::NonOverlappedImplication))
        return {};
    // Both releases reject these consequents when they follow a captured value.
    auto form = antecedentForm(implication->left);
    if (!form && !capturesLocal(implication->left))
        form = consequentForm(implication->right);
    if (!form || !form->site.start())
        return {};
    return {{"KL-SVA-019",
             form->site.start(),
             report.local("Verilator accepts this sequence, but reported wrong results for its "
                          "form. Rewrite it with a fixed delay or an auxiliary register, and "
                          "check a passing and a failing trace.",
                          "Verilator はこの形のシーケンスを受理しますが、誤った結果を報告しました。"
                          "固定の遅延か補助レジスタで書き直し、合格する波形と違反する波形の"
                          "両方で確認してください。"),
             {{"form", form->name}, {"verilator", form->versions}},
             {{stmt.sourceRange.start(), report.local("assertion", "アサーション")}},
             form->site.end()}};
}

AdviceList inspectYosysPath(const InstanceBodySymbol &body, const Report &report) {
    struct Paths : ModuleVisitor<Paths> {
        using ModuleVisitor::handle;
        const Report &report;
        AdviceList result;
        const ImmediateAssertionStatement *check = nullptr;
        bool clocked = false;
        explicit Paths(const Report &report) : report(report) {}

        void handle(const ProceduralBlockSymbol &block) {
            clocked = !block.isFromAssertion &&
                      block.procedureKind != ProceduralBlockKind::Initial &&
                      block.procedureKind != ProceduralBlockKind::Final;
            visitDefault(block);
            clocked = false;
        }
        void handle(const SubroutineSymbol &) {}
        void handle(const ImmediateAssertionStatement &stmt) {
            if (!clocked)
                return;
            check = &stmt;
            stmt.cond.visit(*this);
            check = nullptr;
        }
        void handle(const HierarchicalValueExpression &expr) {
            if (!check || expr.ref.isViaIfacePort() || expr.ref.isUpward())
                return;
            std::string path;
            bool child = false;
            for (auto &element : expr.ref.path) {
                auto kind = element.symbol->kind;
                child |= kind == SymbolKind::Instance;
                if (kind == SymbolKind::InstanceBody || kind == SymbolKind::Root)
                    continue;
                if (!path.empty())
                    path += '.';
                path += element.symbol->name;
            }
            if (!child)
                return;
            auto kind = check->assertionKind;
            result.push_back(
                {"KL-SVA-020",
                 expr.sourceRange.start(),
                 report.local("Yosys 0.70 turns this hierarchical name into a new undriven wire "
                              "and only warns. The check is no longer connected to the instance. "
                              "Bring the signal out through a port.",
                              "Yosys 0.70 はこの階層名を駆動元のない別の線として作り、警告だけを"
                              "出します。検査はインスタンスの信号につながりません。"
                              "ポートで引き出してください。"),
                 {{"path", path},
                  {"kind", kind == AssertionKind::Assert   ? "assert"
                           : kind == AssertionKind::Assume ? "assume"
                                                           : "cover"},
                  {"yosys", "0.70"}},
                 {{expr.symbol.location,
                   report.local("signal in the instance", "インスタンス内の信号")}},
                 expr.sourceRange.end()});
        }
    } scan(report);
    body.visit(scan);
    return std::move(scan.result);
}
} // namespace kl
