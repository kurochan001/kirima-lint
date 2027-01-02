// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "array_pitfalls.h"
#include "assertion_pitfalls.h"
#include "constant_checks.h"
#include "cov_pitfalls.h"
#include "ddr.h"
#include "expression_pitfalls.h"
#include "handbook.h"
#include "issues.h"
#include "kirima_checks.h"
#include "optional.h"
#include "runtime_checks.h"
#include "semantics.h"
#include "series_checks.h"
#include "soc.h"
#include "suite_checks.h"
#include "sva_formal.h"
#include "template_checks.h"
#include "unr.h"
#include "uvm_suite.h"
#include "uvm_contracts.h"
#include "verification.h"
#include <concepts>
#include <slang/analysis/AnalysisManager.h>
#include <slang/analysis/ValueDriver.h>
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/expressions/AssignmentExpressions.h>
#include <slang/ast/expressions/ConversionExpression.h>
#include <slang/ast/expressions/LiteralExpressions.h>
#include <slang/ast/expressions/MiscExpressions.h>
#include <slang/ast/expressions/OperatorExpressions.h>
#include <slang/ast/expressions/SelectExpressions.h>
#include <slang/ast/statements/ConditionalStatements.h>
#include <slang/ast/statements/LoopStatements.h>
#include <slang/ast/statements/MiscStatements.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/CoverSymbols.h>
#include <slang/ast/symbols/PortSymbols.h>
#include <slang/ast/symbols/SubroutineSymbols.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
const Statement *singleStatement(const Statement &s) {
    if (auto block = s.as_if<BlockStatement>())
        return block->blockKind == StatementBlockKind::Sequential ? singleStatement(block->body)
                                                                  : nullptr;
    if (auto list = s.as_if<StatementList>())
        return list->list.size() == 1 ? singleStatement(*list->list.front()) : nullptr;
    return &s;
}

bool reportsError(const Statement &s) {
    auto single = singleStatement(s);
    auto stmt = single ? single->as_if<ExpressionStatement>() : nullptr;
    auto call = stmt ? stmt->expr.as_if<CallExpression>() : nullptr;
    return call && call->isSystemCall() &&
           (call->getSubroutineName() == "$error" || call->getSubroutineName() == "$fatal");
}

// A guard proves only the complete names it tests. A selected bit, a mask or a
// function argument cannot establish that the entire object is known.
bool testsValue(const Expression &arg, const Symbol &symbol) {
    const auto &value = arg.unwrapImplicitConversions();
    if (value.kind == ExpressionKind::NamedValue)
        return value.getSymbolReference() == &symbol;
    if (auto concat = value.as_if<ConcatenationExpression>())
        for (auto item : concat->operands())
            if (testsValue(*item, symbol))
                return true;
    return false;
}

// A later call through ref, an assignment expression or an increment can
// invalidate a known-value check before control reaches the comparison.
bool readOnlyGuard(const Expression &expr) {
    const auto &value = expr.unwrapImplicitConversions();
    switch (value.kind) {
    case ExpressionKind::NamedValue:
    case ExpressionKind::IntegerLiteral:
    case ExpressionKind::UnbasedUnsizedIntegerLiteral:
        return true;
    case ExpressionKind::UnaryOp: {
        auto &unary = value.as<UnaryExpression>();
        return unary.op != UnaryOperator::Preincrement && unary.op != UnaryOperator::Predecrement &&
               unary.op != UnaryOperator::Postincrement &&
               unary.op != UnaryOperator::Postdecrement && readOnlyGuard(unary.operand());
    }
    case ExpressionKind::BinaryOp: {
        auto &binary = value.as<BinaryExpression>();
        return readOnlyGuard(binary.left()) && readOnlyGuard(binary.right());
    }
    case ExpressionKind::ElementSelect: {
        auto &select = value.as<ElementSelectExpression>();
        return readOnlyGuard(select.value()) && readOnlyGuard(select.selector());
    }
    case ExpressionKind::RangeSelect: {
        auto &select = value.as<RangeSelectExpression>();
        return readOnlyGuard(select.value()) && readOnlyGuard(select.left()) &&
               readOnlyGuard(select.right());
    }
    case ExpressionKind::MemberAccess:
        return readOnlyGuard(value.as<MemberAccessExpression>().value());
    case ExpressionKind::Concatenation:
        for (auto item : value.as<ConcatenationExpression>().operands())
            if (!readOnlyGuard(*item))
                return false;
        return true;
    case ExpressionKind::Call: {
        auto &call = value.as<CallExpression>();
        return call.isSystemCall() && call.getSubroutineName() == "$isunknown" &&
               call.arguments().size() == 1 && readOnlyGuard(*call.arguments()[0]);
    }
    default:
        return false;
    }
}

bool provesKnown(const Expression &expr, bool branch, const Symbol &symbol) {
    const auto &guard = expr.unwrapImplicitConversions();
    if (auto unary = guard.as_if<UnaryExpression>();
        unary && unary->op == UnaryOperator::LogicalNot)
        return provesKnown(unary->operand(), !branch, symbol);
    if (auto binary = guard.as_if<BinaryExpression>();
        binary && binary->op == (branch ? BinaryOperator::LogicalAnd : BinaryOperator::LogicalOr))
        return provesKnown(binary->left(), branch, symbol) ||
               provesKnown(binary->right(), branch, symbol);
    auto call = guard.as_if<CallExpression>();
    return !branch && call && call->isSystemCall() && call->getSubroutineName() == "$isunknown" &&
           call->arguments().size() == 1 && testsValue(*call->arguments()[0], symbol);
}

// A concrete pair of operand values, without assuming that a particular
// simulation can reach them. Avoid constants, aliases and transformed expressions.
std::string exampleValueName(const Expression &value) {
    if (value.kind != ExpressionKind::NamedValue || !value.type->isSimpleBitVector())
        return {};
    auto symbol = value.getSymbolReference();
    if (!symbol || (symbol->kind != SymbolKind::Variable && symbol->kind != SymbolKind::Net &&
                    symbol->kind != SymbolKind::FormalArgument))
        return {};
    return std::string(symbol->name);
}

class Rules : public ASTVisitor<Rules, VisitFlags::AllGood> {
    Context &ctx;
    Report &report;
    const analysis::AnalysisManager &manager;
    std::string instance, canonicalParent;
    const InstanceBodySymbol *currentBody = nullptr;
    const ProceduralBlockSymbol *process = nullptr;
    const ProceduralBlockSymbol *enclosing = nullptr; // also set for module-level assertions
    const ImmediateAssertionStatement *assertion = nullptr;
    const ConditionalStatement *parentIf = nullptr;
    // Objects that the enclosing conditions prove to be UVM items, not sequences.
    std::vector<const Expression *> provenItems;
    struct Adjacent {
        const Statement *previous = nullptr;
        const Statement *current = nullptr;
    } adjacent;
    bool inConstraint = false;
    const CallExpression *randomize = nullptr;
    // Use raw source locations so different operators inside one macro stay distinct.
    std::map<std::tuple<SourceLocation, std::string, std::string>, size_t> seen;

    const bool rtl, tb, svaConstraints, svaFormal;
    bool passActions = false;
    bool uvmContracts;
    const bool kirimaPatterns, kirimaReporting, kirimaBus, kirimaState, suiteClass;
    const Statement *parallelList = nullptr;
    FirstUses *fileUses = nullptr;
    // The bits that the conversions around one operand preserve.
    const Expression *converted = nullptr;
    uint64_t keptBits = 0;
    const Type *convertedType = nullptr;
    const RootSymbol *design = nullptr;
    std::set<const Expression *> checkedConstants;
    bool unselected = false; // in a branch that a constant condition excludes
    std::set<const Expression *> groupedKinds;
    bool inUvmPackage = false;
    CoverageFindings coverage, toggles, states;

  public:
    Rules(Context &c, const analysis::AnalysisManager &m)
        : ctx(c), report(c.report), manager(m), rtl(report.opts.selects("rtl")),
          tb(report.opts.selects("tb")),
          svaConstraints(report.opts.enabled("KL-SVA-005") || report.opts.enabled("KL-SVA-006") ||
                         report.opts.enabled("KL-SVA-007")),
          svaFormal(report.opts.enabled("KL-SVA-008") || report.opts.enabled("KL-SVA-009") ||
                    report.opts.enabled("KL-SVA-010") || report.opts.enabled("KL-SVA-011") ||
                    report.opts.enabled("KL-SVA-012")),
          uvmContracts(report.opts.enabled("KL-UVM-004") || report.opts.enabled("KL-UVM-005") ||
                       report.opts.enabled("KL-UVM-006") || report.opts.enabled("KL-UVM-007") ||
                       report.opts.enabled("KL-UVM-008") || report.opts.enabled("KL-UVM-009")),
          kirimaPatterns(report.opts.enabled("KL-UVM-010") || report.opts.enabled("KL-UVM-011") ||
                         report.opts.enabled("KL-UVM-012")),
          kirimaReporting(report.opts.enabled("KL-UVM-013") || report.opts.enabled("KL-UVM-014") ||
                          report.opts.enabled("KL-UVM-015")),
          kirimaBus(report.opts.enabled("KL-UVM-017") || report.opts.enabled("KL-UVM-018")),
          kirimaState(report.opts.enabled("KL-UVM-019") || report.opts.enabled("KL-UVM-020") ||
                      report.opts.enabled("KL-UVM-021")),
          suiteClass(report.opts.enabled("KL-UVM-025") || report.opts.enabled("KL-UVM-027") ||
                     report.opts.enabled("KL-UVM-028") || report.opts.enabled("KL-UVM-030")) {}

    void run(const RootSymbol &root) {
        design = &root;
        if (report.opts.enabled("KL-COV-001"))
            coverage = inspectCoverage(root, report, manager);
        const bool toggle = report.opts.enabled("KL-RTL-035") || report.opts.enabled("KL-RTL-036");
        const bool state = report.opts.enabled("KL-RTL-037") || report.opts.enabled("KL-RTL-038");
        if (toggle || state) {
            const auto writes = collectUnrWrites(root);
            if (toggle)
                toggles = inspectUnrToggle(writes, report, manager);
            if (state)
                states = inspectUnrStates(writes, report, manager);
        }
        passActions = report.opts.enabled("KL-SVA-022") && !disablesVacuousPass(root);
        root.visit(*this);
        if (report.opts.enabled("KL-COV-011"))
            addAdvice(inspectSampling(root, report));
        if (report.opts.enabled("KL-TB-047"))
            addAdvice(inspectEndlessRun(root, ctx));
        if (report.opts.enabled("KL-RTL-068"))
            addAdvice(inspectIcarusRtl(root, report));
        if (report.opts.enabled("KL-TB-050"))
            addAdvice(inspectIcarusTb(root, report));
        if (report.opts.enabled("KL-RTL-069") || report.opts.enabled("KL-TB-051"))
            addAdvice(inspectVerilatorForms(root, report));
        if (report.opts.enabled("KL-SVA-023"))
            addAdvice(inspectAssertionControl(root, report));
    }

    void handle(const InstanceSymbol &symbol) {
        const auto &body = symbol.getCanonicalBody() ? *symbol.getCanonicalBody() : symbol.body;
        if (body.isUninstantiated())
            return;
        auto previous = std::move(instance);
        auto parent = std::move(canonicalParent);
        instance = symbol.getHierarchicalPath();
        // Descendants of a reused body still have the first parent's path.
        // Substitute only the ancestor, preserving generate names and array indices.
        if (!parent.empty() && parent != previous && instance.starts_with(parent + "."))
            instance.replace(0, parent.size(), previous);
        auto savedBody = currentBody;
        currentBody = &body;
        canonicalParent = body.getHierarchicalPath();
        ctx.paths[&body].push_back(instance);
        if (!ctx.portTargets.empty()) {
            for (auto conn : symbol.getPortConnections()) {
                if (auto expr = conn->getExpression()) {
                    auto it = ctx.portTargets.find(expr->sourceRange.start());
                    if (it == ctx.portTargets.end())
                        continue;
                    // Output connections carry the port conversion on the RHS.
                    if (auto assign = expr->as_if<AssignmentExpression>())
                        expr = &assign->right();
                    if (auto conv = expr->as_if<ConversionExpression>();
                        conv && conv->isImplicit()) {
                        auto from = conv->operand().type->getBitWidth();
                        auto to = conv->type->getBitWidth();
                        it->second[{from, to}].insert(instance);
                    }
                }
            }
        }
        if (report.opts.enabled("KL-SVA-013") || report.opts.enabled("KL-SVA-016"))
            addAdvice(inspectSeriesSva(body, report));
        if (report.opts.enabled("KL-SVA-017"))
            addAdvice(inspectResetPolarity(body, report));
        if (report.opts.enabled("KL-SVA-015"))
            addAdvice(inspectChildAssumptions(symbol, report));
        if (report.opts.enabled("KL-RTL-051") || report.opts.enabled("KL-RTL-052"))
            addAdvice(inspectSeriesRtl(body, report));
        if (report.opts.enabled("KL-AMS-001"))
            addAdvice(inspectBridgeNames(body, report));
        if (report.opts.enabled("KL-TB-035"))
            addAdvice(inspectNetReads(body, report));
        if (report.opts.enabled("KL-TB-048"))
            addAdvice(inspectHiddenChanges(body, report));
        if (report.opts.enabled("KL-TB-052"))
            addAdvice(inspectProgramForks(body, report));
        if (report.opts.enabled("KL-RTL-065"))
            addAdvice(inspectSharedIndex(body, report));
        if (report.opts.enabled("KL-TB-046"))
            addAdvice(inspectStartupEdge(body, report));
        if (report.opts.enabled("KL-RTL-053") || report.opts.enabled("KL-RTL-054"))
            addAdvice(inspectVerificationArith(body, report, manager));
        if (report.opts.enabled("KL-TB-021") || report.opts.enabled("KL-TB-023"))
            addAdvice(inspectVerificationEdges(body, report, manager));
        if (report.opts.enabled("KL-TB-024"))
            addAdvice(inspectVerificationSetup(body, report, manager));
        if (report.opts.enabled("KL-RTL-055") || report.opts.enabled("KL-RTL-057"))
            addAdvice(inspectSocTimer(body, report));
        if (report.opts.enabled("KL-RTL-056"))
            addAdvice(inspectSocVector(body, report));
        if (report.opts.enabled("KL-TB-029"))
            addAdvice(inspectSocCvxif(symbol, report));
        if (report.opts.enabled("KL-TB-030") || report.opts.enabled("KL-SVA-018"))
            addAdvice(inspectSocMonitor(body, report));
        if (report.opts.enabled("KL-RTL-058"))
            addAdvice(inspectTicketOrder(body, report));
        if (report.opts.enabled("KL-RTL-059"))
            addAdvice(inspectPartialLoop(body, report));
        if (report.opts.enabled("KL-RTL-060"))
            addAdvice(inspectHiddenInputs(body, report, manager));
        if (report.opts.enabled("KL-RTL-061"))
            addAdvice(inspectTimeZero(body, report, manager));
        if (report.opts.enabled("KL-RTL-062"))
            addAdvice(inspectResetReady(body, report, manager));
        if (report.opts.enabled("KL-TB-031"))
            addAdvice(inspectUnknownLimit(body, report));
        if (report.opts.enabled("KL-TB-032"))
            addAdvice(inspectFixedVector(body, report));
        if (report.opts.enabled("KL-COV-012"))
            addAdvice(inspectStartupCover(body, report));
        if (report.opts.enabled("KL-SVA-020"))
            addAdvice(inspectYosysPath(body, report));
        if (svaConstraints)
            addAdvice(inspectSvaConstraints(body, report));
        if (report.opts.enabled("KL-RTL-018"))
            addAdvice(inspectPortSwaps(symbol, report));
        if (rtl && !report.opts.optionalChecks.empty())
            addAdvice(inspectSequential(body, ctx, manager));
        if (report.opts.enabled("KL-RTL-047"))
            addAdvice(inspectEndBoundary(body, report));
        if (report.opts.enabled("KL-RTL-049"))
            addAdvice(inspectPaddedPort(symbol, report));
        if (report.opts.enabled("KL-RTL-043"))
            addAdvice(inspectHandshake(body, report));
        if (report.opts.enabled("KL-COV-006"))
            addAdvice(inspectRepeatedCovers(body, report));
        for (auto results : {&coverage, &toggles, &states}) {
            if (auto it = results->find(&body); it != results->end())
                addAdvice(it->second);
        }
        body.visit(*this);
        currentBody = savedBody;
        canonicalParent = std::move(parent);
        instance = std::move(previous);
    }

    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }

    void handle(const SubroutineSymbol &method) {
        if (!inUvmPackage &&
            (report.opts.enabled("KL-UVM-022") || report.opts.enabled("KL-UVM-023") ||
             report.opts.enabled("KL-UVM-024")))
            addAdvice(inspectVerificationUvm(method, report));
        if (!inUvmPackage && report.opts.enabled("KL-TB-022"))
            addAdvice(inspectVerificationTb(method, report));
        if (report.opts.enabled("KL-UVM-003")) {
            if (auto item = inspectObjection(method, ctx))
                emitAdvice(*item);
        }
        if (!inUvmPackage && report.opts.enabled("KL-TB-034"))
            addAdvice(inspectStaticRecursion(method, report));
        if (!inUvmPackage && (report.opts.enabled("KL-TB-041") || report.opts.enabled("KL-TB-042")))
            addAdvice(inspectTaskArguments(method, report));
        if (!inUvmPackage && report.opts.enabled("KL-TB-044"))
            addAdvice(inspectSharedDisable(method, report));
        inspectProcess(method.getBody(), method);
        visitDefault(method);
    }

    void handle(const CaseStatement &stmt) {
        if (!inUvmPackage && report.opts.enabled("KL-UVM-018"))
            addAdvice(inspectKirimaBusCase(stmt, report));
        if (report.opts.enabled("KL-RTL-045"))
            addAdvice(inspectLaneTable(stmt, report));
        if (report.opts.enabled("KL-RTL-033") || report.opts.enabled("KL-RTL-034"))
            addAdvice(inspectUnrCase(stmt, report));
        if (report.opts.enabled("KL-TB-055"))
            addAdvice(inspectUnknownMembers(stmt, *design, report));
        visitDefault(stmt);
    }

    void handle(const InsideExpression &expr) {
        if (report.opts.enabled("KL-TB-055"))
            addAdvice(inspectUnknownMembers(expr, *design, report));
        visitDefault(expr);
    }

    void handle(const CoverpointSymbol &point) {
        if (report.opts.enabled("KL-COV-008"))
            addAdvice(inspectWeight(point, report));
        if (report.opts.enabled("KL-COV-013"))
            addAdvice(inspectEmptyBins(point, report));
        visitDefault(point);
    }

    void handle(const CoverCrossSymbol &cross) {
        if (report.opts.enabled("KL-COV-008"))
            addAdvice(inspectWeight(cross, report));
        visitDefault(cross);
    }

    void handle(const CoverageBinSymbol &bin) {
        if (report.opts.enabled("KL-COV-007"))
            addAdvice(inspectDefaultBin(bin, report));
        if (report.opts.enabled("KL-COV-002"))
            addAdvice(inspectTransitions(bin, report));
        visitDefault(bin);
    }

    void handle(const ProceduralBlockSymbol &block) {
        if (!inUvmPackage &&
            (report.opts.enabled("KL-UVM-022") || report.opts.enabled("KL-UVM-024")))
            addAdvice(inspectVerificationUvm(block, report));
        if (!inUvmPackage && report.opts.enabled("KL-TB-022"))
            addAdvice(inspectVerificationTb(block, report));
        if (report.opts.enabled("KL-RTL-041") || report.opts.enabled("KL-RTL-042") ||
            report.opts.enabled("KL-RTL-050"))
            addAdvice(inspectDdrReset(block, report));
        if (report.opts.enabled("KL-RTL-048"))
            addAdvice(inspectReadback(block, report));
        if (report.opts.enabled("KL-COV-003"))
            addAdvice(inspectMeasurement(block, report, instance));
        if (report.opts.enabled("KL-RTL-066"))
            addAdvice(inspectStaleReads(block, report));
        if (report.opts.enabled("KL-RTL-027"))
            addAdvice(inspectSensitivity(block, report));
        if (report.opts.enabled("KL-RTL-064"))
            addAdvice(inspectHeldDelay(block, report));
        if (report.opts.enabled("KL-TB-043"))
            addAdvice(inspectObjectReads(block, report));
        if (!report.opts.optionalChecks.empty())
            addAdvice(inspectCombinational(block, ctx, manager));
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
        if (!block.isFromAssertion)
            inspectProcess(block.getBody(), *block.getParentScope());
        auto previous = process;
        auto outer = std::exchange(enclosing, &block);
        if (!block.isFromAssertion)
            process = &block;
        visitDefault(block);
        process = previous;
        enclosing = outer;
    }

    void handle(const DelayControl &delay) {
        if (report.opts.enabled("KL-TB-016"))
            addAdvice(inspectTimeDelay(delay, report));
        if (process && report.opts.enabled("KL-TB-008"))
            observeDelay(ctx, delay, *process, instance);
        synthesisCheck("KL-SYNTH-001", delay.sourceRange.start(), "delay",
                       report.local("Delay controls", "遅延制御"));
        visitDefault(delay);
    }

    void handle(const NewArrayExpression &expr) {
        synthesisCheck("KL-SYNTH-002", expr.sourceRange.start(), "dynamic array",
                       report.local("Dynamic array allocations", "動的配列の確保"));
        visitDefault(expr);
    }

    void handle(const PackageSymbol &pkg) {
        const bool saved = inUvmPackage;
        inUvmPackage = pkg.name == "uvm_pkg";
        visitDefault(pkg);
        inUvmPackage = saved;
    }

    void handle(const NewClassExpression &expr) {
        // Factory implementations instantiate generic types inside the library.
        if (uvmContracts && !inUvmPackage && report.opts.enabled("KL-UVM-009") &&
            !ctx.sm.isMacroLoc(expr.sourceRange.start())) {
            if (auto item = inspectUvmConstruction(expr, report))
                emitAdvice(*item);
        }
        synthesisCheck("KL-SYNTH-002", expr.sourceRange.start(), "class",
                       report.local("Class allocations", "クラスの生成"));
        visitDefault(expr);
    }

    void handle(const ClassType &type) {
        if (!inUvmPackage &&
            (report.opts.enabled("KL-TB-039") || report.opts.enabled("KL-RAND-006")))
            addAdvice(inspectClassMembers(type, report));
        if (!inUvmPackage && suiteClass)
            addAdvice(inspectSuiteClass(type, ctx));
        if (!inUvmPackage && report.opts.enabled("KL-RAND-010"))
            addAdvice(inspectArraySize(type, report));
        visitDefault(type);
    }

    void handle(const ConcurrentAssertionStatement &stmt) {
        if (report.opts.enabled("KL-SVA-021"))
            addAdvice(inspectPendingSequence(stmt, report));
        if (passActions)
            addAdvice(inspectPassAction(stmt, report));
        if (report.opts.enabled("KL-COV-004") || report.opts.enabled("KL-COV-005"))
            addAdvice(inspectUnrCover(stmt, report));
        if (svaFormal)
            addAdvice(inspectSvaFormal(stmt, report));
        if (report.opts.enabled("KL-SVA-019"))
            addAdvice(inspectVerilatorSequence(stmt, report));
        if (enclosing && (report.opts.enabled("KL-SVA-001") || report.opts.enabled("KL-SVA-002")))
            addAdvice(inspectProperty(stmt, *enclosing, report));
        if (report.opts.enabled("KL-SVA-003"))
            addAdvice(inspectOnehot(stmt, report));
        visitDefault(stmt);
    }

    void handle(const ExpressionStatement &stmt) {
        if (report.opts.enabled("KL-UVM-001") || report.opts.enabled("KL-UVM-002")) {
            if (auto item = inspectUvm(stmt, ctx))
                emitAdvice(*item, ctx.find("unused-result", item->site));
        }
        visitDefault(stmt);
    }

    void handle(const BlockStatement &block) {
        if (report.opts.enabled("KL-TB-004"))
            addAdvice(inspectFork(block, report));
        auto saved = parallelList;
        if (block.blockKind != StatementBlockKind::Sequential)
            parallelList = &block.body;
        visitDefault(block);
        parallelList = saved;
    }

    void handle(const ProceduralAssignStatement &stmt) {
        if (process && report.opts.enabled("KL-TB-009"))
            addAdvice(inspectForce(stmt, *process, report));
        visitDefault(stmt);
    }

    void handle(const MemberAccessExpression &expr) {
        if (report.opts.enabled("KL-TB-054"))
            addAdvice(inspectParenMember(expr, ctx));
        if (report.opts.enabled("KL-TB-006"))
            addAdvice(inspectHandle(expr.value(), expr.member, expr.sourceRange.start(), ctx));
        visitDefault(expr);
    }

    void handle(const CallExpression &call) {
        if (!inUvmPackage && !call.isSystemCall()) {
            if (kirimaPatterns)
                addAdvice(inspectKirimaPatterns(call, report));
            if (kirimaReporting)
                addAdvice(inspectKirimaReporting(call, report));
            if (report.opts.enabled("KL-UVM-016"))
                addAdvice(inspectKirimaFrontdoor(call, report));
        }
        if (report.opts.enabled("KL-SVA-014") && call.isSystemCall())
            addAdvice(inspectSeriesEdge(call, report));
        if (report.opts.enabled("KL-TB-018"))
            addAdvice(inspectDpiSlice(call, report));
        if (uvmContracts) {
            auto item = inspectUvmCall(call, report);
            auto isArgument = [&](const Expression *known) {
                return known->isEquivalentTo(call.arguments()[0]->unwrapImplicitConversions());
            };
            if (item && (item->id != "KL-UVM-006" ||
                         std::none_of(provenItems.begin(), provenItems.end(), isArgument)))
                emitAdvice(*item);
        }
        if (report.opts.enabled("KL-TB-005"))
            addAdvice(inspectDispatch(call, report));
        if (call.thisClass() && !call.isSystemCall() && report.opts.enabled("KL-TB-006")) {
            auto method = std::get<const SubroutineSymbol *>(call.subroutine);
            addAdvice(inspectHandle(*call.thisClass(), *method, call.sourceRange.start(), ctx));
        }
        if (process && call.isSystemCall() && report.opts.synthesis == "portable") {
            static constexpr std::string_view fileCalls[] = {
                "$fopen", "$fclose", "$fwrite", "$fdisplay", "$fscanf", "$fread", "$fgets",
                "$fgetc", "$fflush", "$fseek",  "$ftell",    "$feof",   "$ferror"};
            auto name = call.getSubroutineName();
            if (std::find(std::begin(fileCalls), std::end(fileCalls), name) != std::end(fileCalls))
                synthesisCheck("KL-SYNTH-003", call.sourceRange.start(), name,
                               report.local("File operations", "ファイル入出力"));
        }
        if (tb && call.isSystemCall()) {
            for (auto &issue : inspectFormats(call, ctx)) {
                if (!first(issue.site.start(), issue.id, issue.evidence))
                    continue;
                auto &f = report.add(issue.id, issue.message, ctx.location(issue.site), "advice");
                f["confidence"] = "medium";
                details(f, issue.site.start(), std::move(issue.evidence));
                ctx.relate(f, issue.format, report.local("format specifier", "書式指定子"));
            }
        }
        auto previous = randomize;
        if (tb && call.isSystemCall() && call.getSubroutineName() == "randomize") {
            if (assertion)
                checkStimulus(call);
            randomize = &call;
        }
        visitDefault(call);
        randomize = previous;
    }

    void handle(const ImmediateAssertionStatement &stmt) {
        if (report.opts.enabled("KL-SVA-003") || report.opts.enabled("KL-SVA-004"))
            addAdvice(inspectImmediate(stmt, report));
        const auto previous = assertion;
        if (stmt.assertionKind == AssertionKind::Assert && !stmt.isDeferred)
            assertion = &stmt;
        stmt.visitExprs(*this);
        assertion = previous;
        stmt.visitStmts(*this);
    }

    void handle(const AssignmentExpression &expr) {
        if (!report.opts.optionalChecks.empty())
            addAdvice(inspectAssignment(expr, report));
        if (report.opts.enabled("KL-RTL-031") || report.opts.enabled("KL-RTL-032"))
            addAdvice(inspectArrayAndCarry(expr, report));
        if (report.opts.enabled("KL-TB-012") && !expr.isCompound() && !expr.isLValueArg() &&
            expr.left().type->isIntegral())
            addAdvice(
                inspectReduction(expr.right(), expr.left().type->getBitWidth(), false, report));
        visitDefault(expr);
    }

    void handle(const StreamingConcatenationExpression &expr) {
        if (report.opts.enabled("KL-RTL-010"))
            addAdvice(inspectStream(expr, ctx));
        visitDefault(expr);
    }

    void handle(const PortSymbol &port) {
        if (report.opts.enabled("KL-RTL-007"))
            addAdvice(inspectPortKind(port, report));
        if (report.opts.enabled("KL-RTL-004") && port.direction == ArgumentDirection::Out &&
            port.internalSymbol && port.hasInitializer()) {
            if (auto var = port.internalSymbol->as_if<VariableSymbol>();
                var && var->getType().isIntegral())
                addAdvice(inspectDrivers(*var, port.getInitializer(), ctx, manager));
        }
        visitDefault(port);
    }

    void handle(const VariableSymbol &variable) {
        if (rtl && variable.kind == SymbolKind::Variable)
            checkInitializer(variable);
        if (report.opts.enabled("KL-TB-010"))
            addAdvice(inspectProcessInit(variable, report));
        if (!inUvmPackage && report.opts.enabled("KL-TB-033"))
            addAdvice(inspectStaticInit(variable, report));
        if (report.opts.enabled("KL-TB-012") && variable.getType().isIntegral()) {
            if (auto init = variable.getInitializer())
                addAdvice(inspectReduction(*init, variable.getType().getBitWidth(), false, report));
        }
        visitDefault(variable);
    }

    void handle(const ElementSelectExpression &expr) {
        if (report.opts.enabled("KL-RTL-030") && !assertion)
            addAdvice(inspectIndex(expr, report));
        visitDefault(expr);
    }

    // Covers class constraints and randomize() with blocks without treating
    // arbitrary comparisons in a method or outside the block as constraints.
    void handle(const std::derived_from<Constraint> auto &constraint) {
        if (!inUvmPackage)
            addAdvice(inspectConstraintItem(constraint, report));
        const bool previous = inConstraint;
        inConstraint = true;
        visitDefault(constraint);
        inConstraint = previous;
    }

    void handle(const DistExpression &expr) {
        if (inConstraint && report.opts.enabled("KL-RAND-003"))
            addAdvice(inspectDist(expr, report));
        if (inConstraint && report.opts.enabled("KL-RAND-009"))
            addAdvice(inspectRangeWeight(expr, report));
        visitDefault(expr);
    }

    void handle(const ConcatenationExpression &expr) {
        if (report.opts.enabled("KL-RTL-040"))
            addAdvice(inspectDdrConcat(expr, report));
        visitDefault(expr);
    }

    void handle(const ConversionExpression &expr) {
        if (report.opts.enabled("KL-RTL-063"))
            addAdvice(inspectStreamPadding(expr, report));
        if (report.opts.enabled("KL-RTL-067"))
            addAdvice(inspectFillParameter(expr, report));
        if (report.opts.enabled("KL-TB-014"))
            addAdvice(inspectTimeCast(expr, report));
        if (expr.type->isIntegral()) {
            const uint64_t width = expr.type->getBitWidth();
            keptBits = converted == &expr ? std::min(keptBits, width) : width;
            converted = &expr.operand();
            convertedType = expr.type;
        }
        visitDefault(expr);
    }

    void handle(const ConditionalExpression &expr) {
        // Either branch can supply the value, so both keep the same bits.
        const bool inherits = converted == &expr;
        const uint64_t bits = keptBits;
        for (const auto &condition : expr.conditions) {
            condition.expr->visit(*this);
            if (condition.pattern)
                condition.pattern->visit(*this);
        }
        const auto type = convertedType;
        const auto selected =
            expr.conditions.size() == 1 ? selectedBranch(*expr.conditions[0].expr) : std::nullopt;
        for (auto branch : {&expr.left(), &expr.right()}) {
            if (inherits) {
                converted = branch;
                keptBits = bits;
                convertedType = type;
            }
            const bool previous = unselected;
            unselected |= selected && *selected != (branch == &expr.left());
            branch->visit(*this);
            unselected = previous;
        }
    }

    void handle(const ReturnStatement &stmt) {
        if (stmt.expr && report.opts.enabled("KL-TB-017"))
            addAdvice(inspectConstantDecision(*stmt.expr, true, report));
        visitDefault(stmt);
    }

    void handle(const BinaryExpression &expr) {
        if (!inUvmPackage && kirimaBus) {
            groupKirimaKinds(expr, groupedKinds);
            if (!groupedKinds.erase(&expr))
                addAdvice(inspectKirimaBus(expr, report));
        }
        if (report.opts.enabled("KL-RAND-005"))
            addAdvice(inspectRandomModulo(expr, converted == &expr ? keptBits : 0, report));
        if (report.opts.enabled("KL-RTL-046"))
            addAdvice(inspectAddressOr(expr, report));
        if (report.opts.enabled("KL-RTL-039"))
            addAdvice(inspectDdrComparison(expr, report));
        if (report.opts.enabled("KL-RTL-044"))
            addAdvice(inspectStrobe(expr, report));
        if (report.opts.enabled("KL-TB-015"))
            addAdvice(inspectTimeEquality(expr, report));
        if (inConstraint && report.opts.enabled("KL-RAND-004"))
            addAdvice(inspectConstraintSum(expr, report));
        if (inConstraint && report.opts.enabled("KL-TB-012") && OpInfo::isComparison(expr.op)) {
            addAdvice(inspectReduction(expr.left(), expr.left().type->getBitWidth(), true, report));
            addAdvice(
                inspectReduction(expr.right(), expr.right().type->getBitWidth(), true, report));
        }
        if (report.opts.enabled("KL-RTL-011"))
            addAdvice(inspectLiteralWidth(expr, report));
        if (report.opts.enabled("KL-RTL-070"))
            addAdvice(inspectWidenedNot(expr, *design, report));
        if (report.opts.enabled("KL-RTL-071") && !unselected)
            addAdvice(inspectConstantOverflow(expr, converted == &expr ? convertedType : nullptr,
                                              *design, checkedConstants, report));
        if (report.opts.enabled("KL-TB-007"))
            addAdvice(inspectWildcard(expr, report));
        if (rtl && expr.op == BinaryOperator::ArithmeticShiftRight)
            checkShift(expr);
        if (randomize && expr.op == BinaryOperator::Equality)
            checkShadow(expr);
        // IEEE 1800-2023 11.4.7. The left operand can decide the result alone.
        const bool either = expr.op == BinaryOperator::LogicalOr;
        const bool shortCircuit = either || expr.op == BinaryOperator::LogicalAnd ||
                                  expr.op == BinaryOperator::LogicalImplication;
        const auto first = shortCircuit ? selectedBranch(expr.left()) : std::nullopt;
        if (!first) {
            visitDefault(expr);
            return;
        }
        expr.left().visit(*this);
        const bool previous = unselected;
        unselected |= *first == either;
        expr.right().visit(*this);
        unselected = previous;
    }

    void handle(const NamedValueExpression &expr) {
        if (fileUses && expr.symbol.kind == SymbolKind::Variable)
            fileUses->try_emplace(&expr.symbol, &expr);
        if (!inUvmPackage && report.opts.enabled("KL-UVM-029"))
            addAdvice(inspectSuiteEnum(expr, report));
        visitDefault(expr);
    }

    void handle(const StatementList &list) {
        if (!tb) {
            visitDefault(list);
            return;
        }
        if (parallelList != &list) {
            if (!inUvmPackage && kirimaState)
                addAdvice(inspectKirimaState(list, report));
            if (!inUvmPackage && report.opts.enabled("KL-UVM-026"))
                addAdvice(inspectSuiteReset(list, report));
            if (report.opts.enabled("KL-COV-009") || report.opts.enabled("KL-COV-010"))
                addAdvice(inspectSeriesCoverage(list, report));
            if (!inUvmPackage && report.opts.enabled("KL-TB-025"))
                addAdvice(inspectStreamSlots(list, process, report));
        }
        // A default path may be assigned before entering a nested block.
        // Record the first reference once across the enclosing statement list.
        FirstUses localUses;
        if (!fileUses && report.opts.enabled("KL-TB-019"))
            fileUses = &localUses;
        auto saved = adjacent;
        adjacent = {};
        for (auto item : list.list) {
            adjacent = {adjacent.current, item};
            item->visit(*this);
        }
        adjacent = saved;
        if (parallelList != &list && (fileUses || report.opts.enabled("KL-TB-020")))
            addAdvice(inspectRunControl(list, report, fileUses ? *fileUses : localUses));
        if (fileUses == &localUses)
            fileUses = nullptr;
    }

    void handle(const WhileLoopStatement &stmt) {
        checkCondition(stmt.cond);
        if (!inUvmPackage && report.opts.enabled("KL-TB-045"))
            addAdvice(inspectEndOfFile(stmt, report));
        visitDefault(stmt);
    }

    void handle(const DoWhileLoopStatement &stmt) {
        checkCondition(stmt.cond);
        visitDefault(stmt);
    }

    void handle(const ForeachLoopStatement &stmt) {
        if (!inUvmPackage && report.opts.enabled("KL-TB-026"))
            addAdvice(inspectForeachResize(stmt, report));
        visitDefault(stmt);
    }

    void handle(const ForLoopStatement &stmt) {
        if (stmt.stopExpr)
            checkCondition(*stmt.stopExpr);
        visitDefault(stmt);
    }

    void handle(const ConditionalStatement &stmt) {
        if (stmt.conditions.size() == 1 && !stmt.conditions[0].pattern &&
            report.opts.enabled("KL-TB-017"))
            addAdvice(inspectConstantDecision(*stmt.conditions[0].expr, false, report));
        if (stmt.conditions.size() == 1 && !stmt.conditions[0].pattern)
            checkCondition(*stmt.conditions[0].expr);
        if (process && !assertion && stmt.conditions.size() == 1 && !stmt.conditions[0].pattern &&
            (report.opts.enabled("KL-RTL-028") || report.opts.enabled("KL-RTL-029"))) {
            if (auto item = inspectGuard(*stmt.conditions[0].expr, report)) {
                auto existing =
                    item->id == "KL-RTL-028" ? ctx.find("int-bool-conv", item->site) : nullptr;
                emitAdvice(*item, existing);
            }
        }
        if (tb && stmt.conditions.size() == 1 && !stmt.conditions[0].pattern &&
            reportsError(stmt.ifTrue)) {
            const auto &cond = stmt.conditions[0].expr->unwrapImplicitConversions();
            if (auto cmp = cond.as_if<BinaryExpression>();
                cmp && cmp->op == BinaryOperator::Inequality)
                checkComparison(*cmp, stmt);
        }
        auto previous = parentIf;
        parentIf = &stmt;
        const Expression *condition = stmt.conditions.size() == 1 && !stmt.conditions[0].pattern
                                          ? &*stmt.conditions[0].expr
                                          : nullptr;
        // UVM packing macros use a constant width test to select a method.
        // Keep walking both arms for existing rules, but check API contracts
        // only on the selected arm if slang has proved the condition.
        const auto *value = uvmContracts && condition ? condition->getConstant() : nullptr;
        const bool constant = value && value->isInteger() && !value->hasUnknown();
        const auto selected = condition ? selectedBranch(*condition) : std::nullopt;
        auto visitBranch = [&](const Statement &branch, bool taken) {
            const bool contracts = uvmContracts, excluded = unselected;
            const auto items = provenItems.size();
            // Every condition joined by &&& holds in the first branch (12.6).
            if (uvmContracts && (taken || condition))
                for (auto &part : stmt.conditions)
                    if (!part.pattern)
                        addProvenItems(*part.expr, taken, provenItems);
            if (constant)
                uvmContracts = value->isTrue() == taken;
            unselected |= selected && *selected != taken;
            branch.visit(*this);
            provenItems.resize(items);
            uvmContracts = contracts;
            unselected = excluded;
        };
        stmt.visitExprs(*this);
        visitBranch(stmt.ifTrue, true);
        if (stmt.ifFalse)
            visitBranch(*stmt.ifFalse, false);
        parentIf = previous;
    }

  private:
    // Constant arithmetic often guards itself, as in W < 32 ? 1 << W : 0.
    std::optional<bool> selectedBranch(const Expression &condition) const {
        return report.opts.enabled("KL-RTL-071") ? constantCondition(condition, *design)
                                                 : std::nullopt;
    }

    void inspectProcess(const Statement &body, const Scope &scope) {
        if (inUvmPackage)
            return;
        if (report.opts.enabled("KL-TB-036") || report.opts.enabled("KL-TB-037"))
            addAdvice(inspectDelayValues(body, scope, report));
        if (report.opts.enabled("KL-TB-038"))
            addAdvice(inspectWaitFork(body, report));
        if (report.opts.enabled("KL-TB-040"))
            addAdvice(inspectClockvarReads(body, report));
        if (report.opts.enabled("KL-TB-049"))
            addAdvice(inspectDriveReads(body, scope, report));
        if (report.opts.enabled("KL-TB-053"))
            addAdvice(inspectIgnoredCasts(body, report));
        if (report.opts.enabled("KL-TB-027"))
            addAdvice(inspectDisableFork(body, report));
        if (report.opts.enabled("KL-TB-028"))
            addAdvice(inspectHandleReuse(body, report));
    }

    void checkCondition(const Expression &cond) {
        if (report.opts.enabled("KL-TB-013")) {
            if (auto item = inspectBooleanGuard(cond, report))
                emitAdvice(*item);
        }
        if (report.opts.enabled("KL-TB-011"))
            addAdvice(inspectTraversal(cond, report));
    }

    // Specializations can share a source location but use different widths.
    // Match a bitwise mismatch by operator, an expansion by conversion and widths.
    const Diagnostic *matchingDiagnostic(const Advice &item) const {
        const bool bitwise = item.id == "KL-TB-013";
        const auto option = bitwise ? "bitwise-op-mismatch" : "width-expand";
        auto [begin, end] = ctx.byLocation.equal_range(item.site);
        for (auto it = begin; it != end; ++it) {
            auto &d = *it->second;
            if (d.isError() || ctx.engine.getOptionName(d.code) != option ||
                ctx.merged.contains(&d) || Context::diagnosticBody(d) != currentBody)
                continue;
            if (bitwise)
                return &d;
            if (d.args.size() < 2)
                continue;
            auto matches = [&](size_t i, const char *field) {
                if (auto w = std::get_if<uint64_t>(&d.args[i]))
                    return item.evidence.at(field) == *w;
                if (auto w = std::get_if<int64_t>(&d.args[i]))
                    return item.evidence.at(field) == *w;
                return false;
            };
            if (matches(0, "fromWidth") && matches(1, "toWidth"))
                return &d;
        }
        return nullptr;
    }

    void emitAdvice(Advice &item, const Diagnostic *existing = nullptr) {
        if (!first(item.site, item.id, item.evidence))
            return;
        if (item.id == "KL-RTL-032" || item.id == "KL-RTL-053" || item.id == "KL-TB-012" ||
            item.id == "KL-TB-013")
            existing = matchingDiagnostic(item);
        const bool warning = existing || item.id == "KL-SVA-004" || item.id == "KL-TB-010" ||
                             item.id == "KL-TB-054";
        auto &f = report.add(item.id, std::move(item.message),
                             ctx.location(SourceRange(item.site, item.end)),
                             warning ? "warning" : "advice");
        f["confidence"] = "medium";
        details(f, item.site, std::move(item.evidence));
        for (const auto &[site, message] : item.related)
            ctx.relate(f, site, message);
        if (existing)
            ctx.merge(f, *existing);
    }

    void addAdvice(AdviceList items) {
        for (auto &item : items)
            emitAdvice(item);
    }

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
        // Check the physical primary site before consuming a compiler diagnostic.
        if (!ctx.applies(site, id))
            return false;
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
        if (report.opts.enabled("KL-RTL-004"))
            addAdvice(inspectDrivers(var, var.getInitializer(), ctx, manager));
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
        if (part->type->getBitWidth() == 8 && left.type->getBitWidth() == 8) {
            auto amount = expr.right().unwrapImplicitConversions().as_if<IntegerLiteral>();
            if (amount && !amount->getValue().hasUnknown() && bool(amount->getValue() == 1))
                evidence["example"] = {
                    {"input", "8'h80"}, {"result", "8'h40"}, {"signedResult", "8'hc0"}};
        }
        if (!first(site, "KL-RTL-001", evidence))
            return;
        auto &f = report.add(
            "KL-RTL-001",
            report.local(
                "The part-select drops the sign, so >>> shifts in zeros. For sign extension cast "
                "the slice with $signed before shifting. For zero fill use >>.",
                "部分選択で符号が失われ、>>> はゼロ埋めします。符号拡張するならシフト前に $signed "
                "で変換し、ゼロ埋めなら >> を使います。"),
            ctx.location(part->sourceRange));
        f["summary"] = report.local("Unsigned part-select shifts in zeros.",
                                    "部分選択後の右シフトはゼロ埋めになります。");
        details(f, site, std::move(evidence));
        ctx.relate(f, part->sourceRange.start(),
                   report.local("unsigned part-select", "符号なしの部分選択"));
        if (auto symbol = part->value().getSymbolReference())
            ctx.relate(f, symbol->location, report.local("signed source", "符号付きの宣言"));
        if (auto d = ctx.find("unsigned-arith-shift", left.sourceRange.start()))
            ctx.merge(f, *d);
    }

    void checkStimulus(const CallExpression &call) {
        auto site = call.sourceRange.start();
        Json evidence = {{"call", "randomize"}, {"condition", "immediate-assert"}};
        if (!first(site, "KL-RAND-001", evidence))
            return;
        auto &f =
            report.add("KL-RAND-001",
                       report.local("Skipping assertion evaluation can also skip randomization. "
                                    "Generate stimulus before the assertion and check for failure.",
                                    "アサーション式の評価を省くと乱数生成も消える可能性があります。"
                                    "生成を式の外に移し、失敗を検査してください。"),
                       ctx.location(invocationRange(call)));
        f["summary"] = report.local("Randomization depends on assertion evaluation.",
                                    "乱数生成が assert の評価に依存しています。");
        f["confidence"] = "medium";
        details(f, site, std::move(evidence));
        ctx.relate(f, assertion->sourceRange.start(),
                   report.local("immediate assertion", "即時アサーション"));
    }

    void checkShadow(const BinaryExpression &expr) {
        const auto &lhs = expr.left().unwrapImplicitConversions();
        const auto &rhs = expr.right().unwrapImplicitConversions();
        auto member = lhs.getSymbolReference();
        if (!member || member->kind != SymbolKind::ClassProperty ||
            rhs.getSymbolReference() != member ||
            (lhs.kind != ExpressionKind::MemberAccess && lhs.kind != ExpressionKind::NamedValue) ||
            rhs.kind != lhs.kind)
            return;
        auto a = ctx.find("randomize-var-shadow", lhs.sourceRange.start());
        auto b = ctx.find("randomize-var-shadow", rhs.sourceRange.start());
        if (!a || !b || a == b || a->notes.empty() || b->notes.empty() ||
            a->notes[0].location != b->notes[0].location)
            return;

        auto site = expr.opRange.start();
        Json evidence = {{"operator", "=="},
                         {"member", member->name},
                         {"outerDeclaration", ctx.location(a->notes[0].location)}};
        if (!first(site, "KL-RAND-002", evidence))
            return;
        auto &f = report.add("KL-RAND-002",
                             report.local("Both operands resolve to the same randomized member. "
                                          "Use local:: to reference the caller's variable.",
                                          "両辺が同じ乱数生成対象のメンバーを参照しています。呼び出"
                                          "し側の変数を指定するには local:: を使います。"),
                             ctx.location(expr.opRange));
        f["summary"] = report.local("Both sides refer to the same member.",
                                    "両辺が同じメンバーを参照しています。");
        details(f, site, std::move(evidence));
        ctx.relate(f, a->location, report.local("left operand", "左辺"));
        ctx.relate(f, b->location, report.local("right operand", "右辺"));
        ctx.relate(f, member->location, report.local("member declaration", "メンバー宣言"));
        ctx.merge(f, *a);
        ctx.merge(f, *b);
        if (auto self = ctx.find("tautological-self-compare", site))
            ctx.merge(f, *self);
    }

    bool canContainUnknown(const Expression &value, const ConditionalStatement &stmt) const {
        if (!value.type->isFourState())
            return false;
        if (auto c = value.getConstant(); c && !c->bad() && !c->hasUnknown())
            return false;
        if (value.kind != ExpressionKind::NamedValue)
            return true;
        const auto *symbol = value.getSymbolReference();
        auto guarded = [&](const ConditionalStatement &guard, bool branch) {
            if (!symbol || guard.conditions.size() != 1 || guard.conditions.front().pattern)
                return false;
            auto &cond = *guard.conditions.front().expr;
            return provesKnown(cond, branch, *symbol) && readOnlyGuard(cond);
        };
        if (parentIf) {
            if (singleStatement(parentIf->ifTrue) == &stmt && guarded(*parentIf, true))
                return false;
            if (parentIf->ifFalse && singleStatement(*parentIf->ifFalse) == &stmt &&
                guarded(*parentIf, false))
                return false;
        }
        // A direct return cannot fall through to the immediately following if.
        // Never carry this fact into a nested body or past another statement.
        if (adjacent.current == &stmt && adjacent.previous) {
            auto prev = adjacent.previous->as_if<ConditionalStatement>();
            if (prev && !prev->ifFalse &&
                sequenceBody(prev->ifTrue).kind == StatementKind::Return && guarded(*prev, false))
                return false;
        }
        return true;
    }

    // Re-reading a call, an index or a macro could have side effects. Only offer
    // a whole-condition replacement when the original bytes are exactly two
    // simple signal names, optional horizontal space and the operator.
    void comparisonRemedies(Json &f, const BinaryExpression &cmp, const Expression &a,
                            const Expression &b) {
        if (report.opts.format != "json" || !f["location"].contains("endColumn") ||
            a.type->getBitWidth() != b.type->getBitWidth() ||
            ctx.sm.isMacroLoc(cmp.opRange.start()))
            return;
        auto lhs = exampleValueName(a), rhs = exampleValueName(b);
        if (lhs.empty() || rhs.empty() || lhs == rhs)
            return;

        const auto start = cmp.sourceRange.start(), end = cmp.sourceRange.end();
        const auto &file = ctx.files.at(start.buffer());
        if (file.external || file.path.starts_with("../"))
            return;
        auto bytes = file.bytes.substr(start.offset(), end.offset() - start.offset());
        auto rest = bytes;
        auto take = [&](std::string_view text) {
            if (!rest.starts_with(text))
                return false;
            rest.remove_prefix(text.size());
            while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t'))
                rest.remove_prefix(1);
            return true;
        };
        if (!take(lhs) || !take("!=") || !take(rhs) || !rest.empty())
            return;
        auto mismatch = lhs + " !== " + rhs;
        auto reject = "$isunknown({" + lhs + ", " + rhs + "}) || (" + mismatch + ")";
        f["remedies"] = Json::array(
            {{{"id", "reject-unknown"},
              {"intent",
               report.local("Reject any X or Z.", "X/Z を一つでも含めば不合格にします。")},
              {"sideEffect", report.local("Matching X/Z bits also trigger the error branch.",
                                          "同じ位置に同じ X/Z があってもエラーになります。")},
              {"original", bytes},
              {"replacement", reject}},
             {{"id", "match-unknown"},
              {"intent", report.local("Accept matching X and Z bits.",
                                      "同じ位置の同じ X/Z を一致とします。")},
              {"sideEffect", report.local("Identical unknowns can hide uninitialized data.",
                                          "両辺が同じ未初期化値のときに見逃す可能性があります。")},
              {"original", bytes},
              {"replacement", mismatch}}});
    }

    void checkComparison(const BinaryExpression &cmp, const ConditionalStatement &stmt) {
        auto &a = cmp.left().unwrapImplicitConversions();
        auto &b = cmp.right().unwrapImplicitConversions();
        if (!a.type->isIntegral() || !b.type->isIntegral())
            return;
        bool unknownLeft = canContainUnknown(a, stmt);
        if (!unknownLeft && !canContainUnknown(b, stmt))
            return;
        auto site = cmp.opRange.start();
        Json evidence = {{"operator", "!="},
                         {"leftType", a.type->toString()},
                         {"rightType", b.type->toString()},
                         {"fourState", true}};
        std::string example;
        const auto width = a.type->getBitWidth();
        if (width && width <= 32 && width == b.type->getBitWidth()) {
            auto lhs = exampleValueName(a), rhs = exampleValueName(b);
            if (!lhs.empty() && !rhs.empty() && lhs != rhs) {
                auto zero = std::to_string(width) + "'b" + std::string(width, '0');
                auto x = zero;
                x.back() = 'x';
                auto &lval = unknownLeft ? x : zero;
                auto &rval = unknownLeft ? zero : x;
                evidence["example"] = {{"lhs", lhs},
                                       {"rhs", rhs},
                                       {"leftValue", lval},
                                       {"rightValue", rval},
                                       {"result", "1'bx"}};
                example = report.local("Example: ", "入力例　") + lhs + " = " + lval + ", " + rhs +
                          " = " + rval + ". ";
            }
        }
        if (!first(site, "KL-TB-001", evidence))
            return;
        auto &f = report.add(
            "KL-TB-001",
            example +
                report.local(
                    "When != evaluates to X the error branch is skipped. Check both operands with "
                    "$isunknown to reject all X/Z values, or use !== to accept matching X/Z bits.",
                    "!= が X になるとエラー処理に入りません。X/Z を禁止するなら両辺を $isunknown "
                    "で調べ、同じ X/Z を一致とするなら !== を検討します。"),
            ctx.location(cmp.sourceRange));
        f["summary"] = report.local("An X result skips the error branch.",
                                    "比較結果が X になるとエラーを見逃します。");
        details(f, site, std::move(evidence));
        comparisonRemedies(f, cmp, a, b);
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
    visitor.run(root);
}
} // namespace kl
