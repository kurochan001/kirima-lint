// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/MiscStatements.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
bool reportsError(const Statement &s) {
    if (auto block = s.as_if<BlockStatement>())
        return block->blockKind == StatementBlockKind::Sequential && reportsError(block->body);
    if (auto list = s.as_if<StatementList>())
        return list->list.size() == 1 && reportsError(*list->list.front());
    auto stmt = s.as_if<ExpressionStatement>();
    auto call = stmt ? stmt->expr.as_if<CallExpression>() : nullptr;
    return call && call->isSystemCall() &&
           (call->getSubroutineName() == "$error" || call->getSubroutineName() == "$fatal");
}

class Rules : public ASTVisitor<Rules, VisitFlags::AllGood> {
    Context &ctx;
    Report &report;
    const analysis::AnalysisManager &manager;
    std::string instance;
    const ProceduralBlockSymbol *process = nullptr;
    // Use raw source locations so different operators inside one macro stay distinct.
    std::map<std::tuple<SourceLocation, std::string, std::string>, size_t> seen;

  public:
    Rules(Context &c, const analysis::AnalysisManager &m) : ctx(c), report(c.report), manager(m) {}

    void handle(const InstanceSymbol &symbol) {
        auto previous = instance;
        instance = symbol.getHierarchicalPath();
        const auto &body = symbol.getCanonicalBody() ? *symbol.getCanonicalBody() : symbol.body;
        if (!body.isUninstantiated())
            body.visit(*this);
        instance = std::move(previous);
    }

    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }

    void handle(const ProceduralBlockSymbol &block) {
        if (auto pos = ctx.partial.find(&block); pos != ctx.partial.end()) {
            for (const auto &[symbol, site] : pos->second) {
                Json evidence = {{"variable", symbol->name}, {"process", "always @*"}};
                if (!first(site, "KL-RTL-003", evidence))
                    continue;
                auto &f = report.add(
                    "KL-RTL-003",
                    report.local("An always @* path leaves this value unassigned. Check for "
                                 "unintended storage or provide a default assignment.",
                                 "always @* "
                                 "に代入されない経路があります。意図した値の保持か、既定代入が必要"
                                 "か確認してください。"),
                    ctx.location(site));
                details(f, site, std::move(evidence));
                ctx.relate(f, symbol->location, report.local("declaration", "宣言"));
                ctx.relate(f, block.location,
                           report.local("combinational process", "組み合わせ回路のプロセス"));
            }
        }
        auto previous = process;
        if (!block.isFromAssertion)
            process = &block;
        visitDefault(block);
        process = previous;
    }

    void handle(const DelayControl &delay) {
        synthesisCheck("KL-SYNTH-001", delay.sourceRange.start(), "delay",
                       report.local("Delay controls", "遅延制御"));
        visitDefault(delay);
    }

    void handle(const NewArrayExpression &expr) {
        synthesisCheck("KL-SYNTH-002", expr.sourceRange.start(), "dynamic array",
                       report.local("Dynamic array allocations", "動的配列の確保"));
        visitDefault(expr);
    }

    void handle(const NewClassExpression &expr) {
        synthesisCheck("KL-SYNTH-002", expr.sourceRange.start(), "class",
                       report.local("Class allocations", "クラスの生成"));
        visitDefault(expr);
    }

    void handle(const CallExpression &call) {
        if (process && call.isSystemCall() && report.opts.synthesis == "portable") {
            static constexpr std::string_view fileCalls[] = {
                "$fopen", "$fclose", "$fwrite", "$fdisplay", "$fscanf", "$fread", "$fgets",
                "$fgetc", "$fflush", "$fseek",  "$ftell",    "$feof",   "$ferror"};
            auto name = call.getSubroutineName();
            if (std::find(std::begin(fileCalls), std::end(fileCalls), name) != std::end(fileCalls))
                synthesisCheck("KL-SYNTH-003", call.sourceRange.start(), name,
                               report.local("File operations", "ファイル入出力"));
        }
        visitDefault(call);
    }

    void handle(const VariableSymbol &variable) {
        if (report.opts.profile == "rtl" && variable.kind == SymbolKind::Variable)
            checkInitializer(variable);
        visitDefault(variable);
    }

    void handle(const BinaryExpression &expr) {
        if (report.opts.profile == "rtl" && expr.op == BinaryOperator::ArithmeticShiftRight)
            checkShift(expr);
        visitDefault(expr);
    }

    void handle(const ConditionalStatement &stmt) {
        if (report.opts.profile == "tb" && stmt.conditions.size() == 1 &&
            !stmt.conditions[0].pattern && reportsError(stmt.ifTrue)) {
            const auto &cond = stmt.conditions[0].expr->unwrapImplicitConversions();
            if (auto cmp = cond.as_if<BinaryExpression>();
                cmp && cmp->op == BinaryOperator::Inequality)
                checkComparison(*cmp);
        }
        visitDefault(stmt);
    }

  private:
    void synthesisCheck(const std::string &id, SourceLocation loc, std::string_view construct,
                        std::string label) {
        if (!process || report.opts.synthesis != "portable")
            return;
        Json evidence = {{"policy", "portable"},
                         {"construct", construct},
                         {"process", toString(process->procedureKind)}};
        if (!first(loc, id, evidence))
            return;
        auto &f = report.add(
            id,
            label +
                report.local(" are excluded by the portable RTL policy. Check the synthesis scope.",
                             "は portable 合成方針の対象外です。合成範囲を確認してください。"),
            ctx.location(loc));
        details(f, loc, std::move(evidence));
        ctx.relate(f, process->location, report.local("RTL process", "RTL プロセス"));
    }

    bool first(SourceLocation site, const std::string &id, const Json &evidence) {
        auto [it, inserted] =
            seen.try_emplace(std::make_tuple(site, id, evidence.dump()), report.findings.size());
        if (!inserted && !instance.empty()) {
            auto &instances = report.findings[it->second]["instances"];
            if (std::find(instances.begin(), instances.end(), instance) == instances.end())
                instances.push_back(instance);
        }
        return inserted;
    }

    void details(Json &finding, SourceLocation site, Json evidence) {
        finding["evidence"] = std::move(evidence);
        if (!instance.empty())
            finding["instances"] = Json::array({instance});
        ctx.macroOrigin(finding, site);
    }

    void checkInitializer(const VariableSymbol &var) {
        auto scope = var.getParentScope();
        if (!scope ||
            (scope->asSymbol().kind != SymbolKind::InstanceBody &&
             scope->asSymbol().kind != SymbolKind::GenerateBlock) ||
            var.flags.has(VariableFlags::Const) || !var.getType().isIntegral())
            return;
        const auto *init = var.getInitializer();
        if (!init || (init->getConstant() && !init->getConstant()->bad()))
            return;
        for (auto driver : manager.getDrivers(var)) {
            if (!driver->flags.has(analysis::DriverFlags::Initializer))
                return;
        }
        Strings refs;
        std::vector<const Diagnostic *> diagnostics;
        init->visitSymbolReferences([&](const Expression &ref, const Symbol &source) {
            if (&source == &var ||
                (source.kind != SymbolKind::Net && source.kind != SymbolKind::Variable))
                return;
            // Use slang's evaluated reads, excluding e.g. $bits(signal).
            if (auto original = ctx.find("static-init-value", ref.sourceRange.start())) {
                refs.emplace_back(source.name);
                diagnostics.push_back(original);
            }
        });
        if (refs.empty())
            return;
        Json evidence = {{"variable", var.name}, {"references", refs}, {"laterDriver", false}};
        if (!first(var.location, "KL-RTL-002", evidence))
            return;
        auto &f = report.add(
            "KL-RTL-002",
            report.local(
                "This initializer can read a signal before its value is available. The variable is "
                "initialized once and has no later driver. Use a continuous assignment if it "
                "should track changes.",
                "初期化時に参照先の値が未確定の可能性があります。変数の初期化は一度だけで、以後の駆"
                "動がありません。信号の変化に追従させるなら連続代入を検討してください。"),
            ctx.location(var.location));
        details(f, var.location, std::move(evidence));
        for (auto d : diagnostics) {
            ctx.merge(f, *d);
            ctx.relate(f, d->location,
                       report.local("signal read at initialization", "初期化での信号参照"));
        }
    }

    void checkShift(const BinaryExpression &expr) {
        const auto &left = expr.left();
        auto part = left.unwrapImplicitConversions().as_if<RangeSelectExpression>();
        if (!part || left.type->isSigned() || !part->value().type->isIntegral() ||
            !part->value().type->isSigned() || part->type->isSigned())
            return;

        auto site = expr.opRange.start();
        Json evidence = {{"operator", ">>>"},
                         {"sourceType", part->value().type->toString()},
                         {"selectedType", part->type->toString()},
                         {"effectiveType", left.type->toString()}};
        if (!first(site, "KL-RTL-001", evidence))
            return;
        auto &f = report.add(
            "KL-RTL-001",
            report.local(
                "The part-select drops the sign, so >>> shifts in zeros. For sign extension cast "
                "the slice with $signed before shifting. For zero fill use >>.",
                "部分選択で符号が失われ、>>> はゼロ埋めします。符号拡張するならシフト前に $signed "
                "で変換し、ゼロ埋めなら >> を使います。"),
            ctx.location(site));
        details(f, site, std::move(evidence));
        ctx.relate(f, part->sourceRange.start(),
                   report.local("unsigned part-select", "符号なしの部分選択"));
        if (auto symbol = part->value().getSymbolReference())
            ctx.relate(f, symbol->location, report.local("signed source", "符号付きの宣言"));
        if (auto d = ctx.find("unsigned-arith-shift", left.sourceRange.start()))
            ctx.merge(f, *d);
    }

    void checkComparison(const BinaryExpression &cmp) {
        auto &a = cmp.left().unwrapImplicitConversions();
        auto &b = cmp.right().unwrapImplicitConversions();
        if (!a.type->isIntegral() || !b.type->isIntegral() ||
            (!a.type->isFourState() && !b.type->isFourState()))
            return;
        auto site = cmp.opRange.start();
        Json evidence = {{"operator", "!="},
                         {"leftType", a.type->toString()},
                         {"rightType", b.type->toString()},
                         {"fourState", true}};
        if (!first(site, "KL-TB-001", evidence))
            return;
        auto &f = report.add(
            "KL-TB-001",
            report.local(
                "When != evaluates to X the error branch is skipped. Check both operands with "
                "$isunknown to reject all X/Z values, or use !== to accept matching X/Z bits.",
                "!= が X になるとエラー処理に入りません。X/Z を禁止するなら両辺を $isunknown "
                "で調べ、同じ X/Z を一致とするなら !== を検討します。"),
            ctx.location(site));
        details(f, site, std::move(evidence));
        for (auto operand : {&a, &b}) {
            if (auto symbol = operand->getSymbolReference(); symbol && operand->type->isFourState())
                ctx.relate(f, symbol->location,
                           report.local("four-state operand", "4 値オペランドの宣言"));
        }
    }
};
} // namespace

void runRules(Context &context, const RootSymbol &root, const analysis::AnalysisManager &manager) {
    Rules visitor(context, manager);
    root.visit(visitor);
}
} // namespace kl
