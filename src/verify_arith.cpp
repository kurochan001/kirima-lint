// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "verification.h"
#include <algorithm>
#include <slang/analysis/AnalysisManager.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const ValueSymbol *signal(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    if (value.kind != ExpressionKind::NamedValue || !value.type->isSimpleBitVector())
        return nullptr;
    auto sym = value.getSymbolReference();
    if (!sym || (sym->kind != SymbolKind::Variable && sym->kind != SymbolKind::Net))
        return nullptr;
    return &sym->as<ValueSymbol>();
}

// IEEE 1800-2023 11.6.1, 11.8.2. Only infer the range for plain unsigned
// operands. Check the bound addition width, before the later extension.
const BinaryExpression *narrowSum(const ValueSymbol &target, const Expression &value) {
    auto sum = value.as_if<BinaryExpression>();
    if (!sum || sum->op != BinaryOperator::Add || sum->type->isSigned() ||
        sum->type->getBitWidth() != target.getType().getBitWidth())
        return nullptr;
    auto left = signal(sum->left()), right = signal(sum->right());
    if (!left || !right || left == &target || right == &target || left->getType().isSigned() ||
        right->getType().isSigned())
        return nullptr;
    auto width = std::max(left->getType().getBitWidth(), right->getType().getBitWidth());
    return width == sum->type->getBitWidth() ? sum : nullptr;
}

bool allZ(const Expression &value) {
    if (auto fill = value.as_if<UnbasedUnsizedIntegerLiteral>())
        return exactlyEqual(fill->getLiteralValue(), logic_t::z);
    if (auto number = value.as_if<IntegerLiteral>()) {
        auto bits = number->getValue();
        return bits.countZs() == bits.getBitWidth();
    }
    return false;
}

// IEEE 1800-2023 6.11.2. Follow implicit conversions only. A cast to a
// two-state type is an explicit choice, and an X branch is not a release.
void inspectRelease(AdviceList &result, const ValueSymbol &target, const Expression &value,
                    const Report &report) {
    auto choice = value.as_if<ConditionalExpression>();
    if (!choice || choice->knownSide() || choice->conditions.size() != 1 ||
        choice->conditions.front().pattern || target.getType().isFourState())
        return;
    auto &a = choice->left().unwrapImplicitConversions();
    auto &b = choice->right().unwrapImplicitConversions();
    bool first = allZ(a);
    if (first == allZ(b))
        return;
    // An X/Z constant also has no known side, but it cannot toggle an output enable.
    EvalContext ctx(target);
    if (choice->conditions.front().expr->eval(ctx))
        return;
    auto site = (first ? a : b).sourceRange;
    result.push_back(
        {"KL-RTL-054",
         site.start(),
         report.local("The two-state destination converts Z to 0. Use a four-state signal if "
                      "this branch should release the bus.",
                      "2 値の代入先では Z が 0 に変わります。バスを解放する分岐なら、"
                      "4 値の信号を使ってください。"),
         {{"target", target.name},
          {"width", target.getType().getBitWidth()},
          {"highImpedanceBranch", first ? "true" : "false"}},
         {{target.location, report.local("two-state destination", "2 値の代入先")},
          {choice->opLoc, report.local("conditional operator", "条件演算子")}},
         site.end()});
}

struct Extension {
    const ValueSymbol *source;
    const ValueSymbol *target;
    SourceRange site;
};

struct Transfers : ASTVisitor<Transfers, VisitFlags::AllGood> {
    const InstanceBodySymbol &body;
    const Report &report;
    const bool carry, release;
    std::map<const ValueSymbol *, const BinaryExpression *> sums;
    std::vector<Extension> extensions;
    AdviceList result;

    Transfers(const InstanceBodySymbol &body, const Report &report)
        : body(body), report(report), carry(report.opts.enabled("KL-RTL-053")),
          release(report.opts.enabled("KL-RTL-054")) {}

    void add(const ValueSymbol &target, const Expression &rhs) {
        auto &type = target.getType();
        if (!type.isSimpleBitVector())
            return;
        auto &value = rhs.unwrapImplicitConversions();
        if (release)
            inspectRelease(result, target, value, report);
        if (!carry || type.isSigned())
            return;

        // Driver analysis may combine multiple writes by one process. Do not
        // infer a direct sum from a variable which is also assigned elsewhere.
        auto [entry, inserted] = sums.try_emplace(&target, nullptr);
        entry->second = inserted ? narrowSum(target, value) : nullptr;

        auto cast = value.as_if<ConversionExpression>();
        if (cast && (!cast->type->isSimpleBitVector() || cast->type->isSigned() ||
                     cast->type->getBitWidth() != type.getBitWidth()))
            return;
        auto source = signal(cast ? cast->operand() : value);
        if (source && source->getParentScope() == &body && !source->getType().isSigned() &&
            source->getType().getBitWidth() < type.getBitWidth())
            extensions.push_back({source, &target, value.sourceRange});
    }

    // An indirect write can invalidate a sum, even if the driver analysis
    // folds it into a preceding assignment or omits a force altogether.
    void exclude(const Expression &expr) {
        if (carry)
            expr.visitSymbolReferences([&](const Expression &, const Symbol &sym) {
                if (sym.isValue())
                    sums[&sym.as<ValueSymbol>()] = nullptr;
            });
    }

    void handle(const ProceduralAssignStatement &stmt) {
        if (auto assign = stmt.assignment.as_if<AssignmentExpression>())
            exclude(assign->left());
    }

    void handle(const UnaryExpression &expr) {
        if (OpInfo::isLValue(expr.op))
            exclude(expr.operand());
        else
            visitDefault(expr);
    }

    void handle(const AssignmentExpression &expr) {
        auto target = signal(expr.left());
        if (target && target->getParentScope() == &body && !expr.isCompound() &&
            !expr.timingControl && !expr.isLValueArg()) {
            add(*target, expr.right());
        } else {
            exclude(expr.left());
        }
        expr.right().visit(*this);
    }

    void checkExtensions(const analysis::AnalysisManager &manager) {
        for (auto &[source, target, site] : extensions) {
            auto pos = sums.find(source);
            if (pos == sums.end() || !pos->second)
                continue;
            auto drivers = manager.getDrivers(*source);
            if (drivers.size() > 1)
                continue;
            auto &sum = *pos->second;
            auto bits = source->getType().getBitWidth();
            result.push_back(
                {"KL-RTL-053",
                 site.start(),
                 report.local(
                     "Widening this intermediate sum cannot recover the carry. Keep "
                     "an extra bit in the intermediate signal or assign the addition "
                     "directly to the wider destination.",
                     "中間信号に格納した後で幅を広げても桁上がりを復元できません。"
                     "中間信号を 1 ビット広げるか、幅の広い代入先に和を直接代入してください。"),
                 {{"intermediate", source->name},
                  {"target", target->name},
                  {"fromWidth", bits},
                  {"toWidth", target->getType().getBitWidth()},
                  {"requiredWidth", bits + 1}},
                 {{sum.opRange.start(), report.local("addition", "加算")},
                  {source->location, report.local("intermediate signal", "中間信号の宣言")}},
                 site.end()});
        }
    }
};
} // namespace

AdviceList inspectVerificationArith(const InstanceBodySymbol &body, const Report &report,
                                    const analysis::AnalysisManager &manager) {
    Transfers scan(body, report);
    // A variable initializer runs only once. Check its conversion without
    // treating it as a continuing arithmetic data path.
    if (scan.release) {
        for (auto &var : body.membersOfType<VariableSymbol>()) {
            if (auto init = var.getInitializer(); init && var.getType().isSimpleBitVector())
                inspectRelease(scan.result, var, init->unwrapImplicitConversions(), report);
        }
    }
    for (auto &net : body.membersOfType<NetSymbol>()) {
        if (auto init = net.getInitializer(); init && !net.getDelay())
            scan.add(net, *init);
    }
    for (auto &symbol : body.membersOfType<ContinuousAssignSymbol>()) {
        auto assign = symbol.getAssignment().as_if<AssignmentExpression>();
        if (assign && !symbol.getDelay())
            scan.handle(*assign);
    }
    for (auto &proc : body.membersOfType<ProceduralBlockSymbol>()) {
        if (!proc.isFromAssertion)
            proc.getBody().visit(scan);
    }
    scan.checkExtensions(manager);
    return std::move(scan.result);
}
} // namespace kl
