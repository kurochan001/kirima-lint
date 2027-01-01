// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "analysis.h"
#include <algorithm>
#include <filesystem>
#include <slang/analysis/AnalysisManager.h>
#include <slang/ast/Compilation.h>
#include <slang/ast/symbols/CompilationUnitSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/symbols/ParameterSymbols.h>
#include <slang/ast/types/DeclaredType.h>
#include <slang/parsing/Parser.h>
#include <slang/parsing/Preprocessor.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxTree.h>
#include <stdexcept>
#if KL_WITH_TIDY
#include <TidyFactory.h>
#endif

namespace kl {
using namespace slang;

Context::Context(Report &report, SourceManager &sm, DiagnosticEngine &engine,
                 const Diagnostics &diagnostics)
    : report(report), sm(sm), engine(engine) {
    for (const auto &d : diagnostics) {
        byLocation.emplace(d.location, &d);
        auto name = engine.getOptionName(d.code);
        if (name == "port-width-expand" || name == "port-width-trunc")
            portTargets.try_emplace(d.location);
        if (name == "dynamic-cast-const" && d.args.size() == 3) {
            if (auto outcome = std::get_if<std::string>(&d.args.back()))
                castTypes.try_emplace(CastSite{d.location, *outcome});
        }
    }
}

void Context::relate(Json &f, SourceLocation loc, const std::string &message) const {
    relate(f, SourceRange(loc, {}), message);
}

void Context::relate(Json &f, SourceRange range, const std::string &message) const {
    Json r = location(range);
    if (r.is_null())
        return;
    r["message"] = message;
    auto &related = f["relatedLocations"];
    if (std::find(related.begin(), related.end(), r) == related.end())
        related.push_back(std::move(r));
}

void Context::macroOrigin(Json &f, SourceLocation loc) const {
    if (loc && loc != SourceLocation::NoLocation && sm.isMacroLoc(loc))
        relate(f, sm.getFullyOriginalLoc(loc), report.local("macro source", "マクロ展開元"));
}

const Diagnostic *Context::find(std::string_view name, SourceLocation at) const {
    auto [it, end] = byLocation.equal_range(at);
    for (; it != end; ++it) {
        const auto *d = it->second;
        if (engine.getOptionName(d->code) == name && !d->isError())
            return d;
    }
    return nullptr;
}

void Context::merge(Json &f, const Diagnostic &d) {
    merged.insert(&d);
    f["originalDiagnostics"].push_back({{"origin", "slang"},
                                        {"id", engine.getOptionName(d.code)},
                                        {"message", engine.formatMessage(d)},
                                        {"location", location(d.location)}});
    for (const auto &note : d.notes)
        relate(f, note.location, engine.formatMessage(note));
}

const ast::InstanceBodySymbol *Context::diagnosticBody(const Diagnostic &diag) {
    if (!diag.symbol)
        return nullptr;
    auto body = diag.symbol->as_if<ast::InstanceBodySymbol>();
    if (auto inst = diag.symbol->as_if<ast::InstanceSymbol>())
        body = inst->getCanonicalBody() ? inst->getCanonicalBody() : &inst->body;
    if (!body) {
        if (auto scope = diag.symbol->getParentScope())
            body = scope->getContainingInstance();
    }
    return body;
}

void Context::addInstances(Json &finding, const Diagnostic &diag) const {
    auto name = engine.getOptionName(diag.code);
    if (name == "port-width-expand" || name == "port-width-trunc") {
        auto target = portTargets.find(diag.location);
        const auto &evidence = finding.at("evidence");
        if (target != portTargets.end() && evidence.contains("fromWidth") &&
            evidence.at("fromWidth").is_number() && evidence.at("toWidth").is_number()) {
            auto pathsForWidth = target->second.find(
                {evidence.at("fromWidth").get<uint64_t>(), evidence.at("toWidth").get<uint64_t>()});
            if (pathsForWidth != target->second.end()) {
                finding["instances"] = pathsForWidth->second;
                finding["evidence"]["instance"] = *pathsForWidth->second.begin();
                return;
            }
        }
    }
    auto body = diagnosticBody(diag);
    if (!body || !body->parentInstance)
        return;
    auto found = paths.find(body);
    if (found != paths.end()) {
        finding["instances"] = found->second;
        finding["evidence"]["instance"] = found->second.front();
    } else {
        finding["evidence"]["instance"] = body->parentInstance->getHierarchicalPath();
    }
}

bool Context::collect(const Diagnostics &diagnostics, std::string_view stage) {
    bool ok = true;
    // Generic class specializations can repeat the same cast site in varying
    // order. Keep successful and failed casts separate, with every raw message.
    std::map<std::pair<SourceLocation, std::string>, size_t> casts;
    for (const auto &d : diagnostics) {
        if (merged.contains(&d))
            continue;
        std::string name(engine.getOptionName(d.code));
        if (name.empty())
            name = toString(d.code);
        const bool error = d.isError() || name == "missing-top";
        // Slang enables instance-specific output checks for the entire design.
        // Keep common diagnostics, including undriven-port, in every role.
        if (!error && (name == "partially-undriven-port" || name == "undriven-port-instance") &&
            !matchesRole(d.location, "rtl"))
            continue;
        // Keep style checks opt-in, including the newline-at-EOF convention.
        if (!error &&
            (name == "newline-eof" || name.starts_with("unused-") ||
             name.starts_with("unassigned-")) &&
            name != "unused-result")
            continue;
        if (!error && name == "dynamic-cast-const" && d.args.size() == 3) {
            if (auto outcome = std::get_if<std::string>(&d.args.back())) {
                auto [it, inserted] =
                    casts.try_emplace(std::make_pair(d.location, *outcome), report.findings.size());
                if (inserted) {
                    auto &f = report.add("slang/" + name, engine.formatMessage(d),
                                         location(d.location), "warning", "slang");
                    f["evidence"] = {
                        {"stage", stage}, {"code", toString(d.code)}, {"outcome", *outcome}};
                    macroOrigin(f, d.location);
                }
                merge(report.findings[it->second], d);
                continue;
            }
        }
        if (error)
            ok = false;
        auto &f = report.add("slang/" + name, engine.formatMessage(d), location(d.location),
                             error ? "error" : "warning", "slang");
        f["evidence"] = {{"stage", stage}, {"code", toString(d.code)}};
        if (name == "width-trunc" || name == "width-expand" || name == "port-width-trunc" ||
            name == "port-width-expand") {
            if (d.args.size() >= 2) {
                auto width = [&](size_t i) -> Json {
                    if (auto value = std::get_if<uint64_t>(&d.args[i]))
                        return *value;
                    if (auto value = std::get_if<int64_t>(&d.args[i]))
                        return *value;
                    return nullptr;
                };
                f["evidence"]["fromWidth"] = width(0);
                f["evidence"]["toWidth"] = width(1);
            }
        }
        addInstances(f, d);
        if (d.coalesceCount)
            f["evidence"]["slangCoalesceCount"] = *d.coalesceCount;
        macroOrigin(f, d.location);
        for (const auto &note : d.notes)
            relate(f, note.location, engine.formatMessage(note));
    }
    for (const auto &[key, index] : casts) {
        auto &f = report.findings[index];
        auto &originals = f["originalDiagnostics"];
        std::sort(originals.begin(), originals.end());
        auto matches = castTypes.find(key);
        if (matches != castTypes.end() && !matches->second.empty()) {
            auto &pairs = f["evidence"]["classPairs"];
            for (const auto &[src, dest] : matches->second)
                pairs.push_back({{"source", src}, {"destination", dest}});
        }
        // Retain the original messages even if the set of class pairs is larger.
        const auto variants = matches != castTypes.end() && !matches->second.empty()
                                  ? matches->second.size()
                                  : originals.size();
        if (variants > 1)
            f["message"] = report.local("$cast will always ", "$cast の判定結果が一定です　") +
                           key.second +
                           report.local(" for some specializations. Check the original type pairs.",
                                        "。特殊化ごとの型の組を確認してください。");
    }
    report.checks[stage] = ok ? "complete" : "failed";
    if (!ok)
        report.failure = std::max(report.failure, 2);
    return ok;
}

static void runTidy(Context &ctx, const ast::RootSymbol &root,
                    const analysis::AnalysisManager &manager) {
    auto &report = ctx.report;
    if (report.opts.tidy.empty())
        return;
    report.checks["tidy"] = "failed";
#if KL_WITH_TIDY
    Registry::setSourceManager(&ctx.sm);
    const auto registered = Registry::getRegisteredChecks();
    for (const auto &name : report.opts.tidy) {
        if (std::find(registered.begin(), registered.end(), name) == registered.end()) {
            report.fail(
                3, "KL-TIDY",
                report.local("Unavailable slang-tidy check: ", "利用できない slang-tidy 検査: ") +
                    name);
            return;
        }
    }
    for (const auto &name : report.opts.tidy) {
        auto check = Registry::create(name);
        ctx.engine.setMessage(check->diagCode(), check->diagMessage());
        if (!check->check(root, manager) && check->getDiagnostics().empty()) {
            report.fail(3, "KL-TIDY", "slang-tidy: " + name);
            return;
        }
        for (const auto &d : check->getDiagnostics()) {
            auto &f = report.add("slang-tidy/" + name, ctx.engine.formatMessage(d),
                                 ctx.location(d.location), "advice", "slang-tidy");
            ctx.macroOrigin(f, d.location);
            for (const auto &note : d.notes)
                ctx.relate(f, note.location, ctx.engine.formatMessage(note));
        }
    }
    report.checks["tidy"] = "complete";
#else
    (void)root;
    (void)manager;
    report.fail(3, "KL-TIDY",
                report.local("Built without slang-tidy.", "slang-tidy が組み込まれていません。"));
#endif
}

// A simple -G name may be accepted by the option parser even if it matches
// no selected top. The expression must reach each matching value parameter.
static bool topOverrideApplied(const ast::RootSymbol &root, std::string_view name) {
    bool matched = false;
    for (auto top : root.topInstances) {
        const auto &body = top->body;
        for (auto parameter : body.getParameters()) {
            const auto &symbol = parameter->symbol;
            if (symbol.name != name || symbol.kind != ast::SymbolKind::Parameter)
                continue;
            // A second top may expose a localparam of the same name. The
            // pinned frontend can attach the override to that declaration too.
            const auto *node = body.hierarchyOverrideNode;
            if (parameter->isLocalParam() || !node)
                return false;
            auto entry = node->paramOverrides.find(symbol.getSyntax());
            if (entry == node->paramOverrides.end() || !entry->second.expr ||
                symbol.getDeclaredType()->getInitializerSyntax() != entry->second.expr)
                return false;
            matched = true;
        }
    }
    return matched;
}

static void analyzeOne(Report &report) {
    const auto &opts = report.opts;
    report.checks["tidy"] = opts.tidy.empty() ? "disabled" : "skipped";
    const auto lang = opts.standard == "1800-2023"   ? LanguageVersion::v1800_2023
                      : opts.standard == "1800-2017" ? LanguageVersion::v1800_2017
                                                     : LanguageVersion::v1364_2005;
    SourceManager sm;
    for (const auto &dir : opts.includes) {
        if (auto ec = sm.addUserDirectories(dir))
            throw std::invalid_argument(dir + ": " + ec.message());
    }
    parsing::PreprocessorOptions pp;
    pp.predefines = opts.defines;
    // In the pinned preprocessor, skipped include guards retain their resolved
    // buffer in IncludeMetadata only when a buffer callback is registered.
    auto observeBuffers = [](BufferID, bool, bool) {};
    pp.bufferChangeCB = observeBuffers;
    parsing::LexerOptions lexer;
    parsing::ParserOptions parser;
    ast::CompilationOptions co;
    co.languageVersion = lexer.languageVersion = pp.languageVersion = parser.languageVersion = lang;
    if (!opts.timescale.empty()) {
        co.defaultTimeScale = TimeScale::fromString(opts.timescale);
        if (!co.defaultTimeScale)
            throw std::invalid_argument("invalid --timescale: " + opts.timescale);
    }
    co.paramOverrides = opts.parameters;
    if (!opts.top.empty())
        co.topModules.insert(opts.top);
    Bag syntaxOptions(pp, lexer, parser);
    ast::Compilation compilation{Bag(co)};
    // A type-erased option lookup can silently fall back to defaults if the
    // app and slang disagree on type identity. Never report that as a pass.
    const auto &effective = compilation.getOptions();
    if (effective.languageVersion != co.languageVersion ||
        effective.defaultTimeScale != co.defaultTimeScale ||
        effective.topModules != co.topModules || effective.paramOverrides != co.paramOverrides ||
        !syntaxOptions.get<parsing::PreprocessorOptions>() ||
        !syntaxOptions.get<parsing::LexerOptions>() || !syntaxOptions.get<parsing::ParserOptions>())
        throw std::runtime_error("slang did not retain the requested analysis options");
    DiagnosticEngine engine(sm);
    // Keep the user's source order and bind each spelling to the very buffer
    // passed to the parser, including when a source path traverses a symlink.
    std::vector<SourceBuffer> buffers;
    for (const auto &file : opts.sources) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec))
            throw std::invalid_argument("cannot open " + file);
        auto buffer = sm.readSource(file);
        if (!buffer)
            throw std::invalid_argument(file + ": " + buffer.error().message());
        auto requested = workspacePath(file);
        auto actual = workspacePath(sm.getFullPath(buffer->id));
        if (requested != actual)
            report.sourceAliases.emplace(requested, actual);
        if (opts.singleUnit)
            buffers.push_back(*buffer);
        else
            compilation.addSyntaxTree(syntax::SyntaxTree::fromBuffer(*buffer, sm, syntaxOptions));
    }
    if (opts.singleUnit)
        compilation.addSyntaxTree(syntax::SyntaxTree::fromBuffers(buffers, sm, syntaxOptions));

    const auto &root = compilation.getRoot();
    const auto &diagnostics = compilation.getAllDiagnostics();
    Context ctx(report, sm, engine, diagnostics);
    for (const auto &tree : compilation.getSyntaxTrees())
        ctx.indexSource(*tree);
    // Syntax errors can be present in the trees even if elaboration recovered.
    if (std::any_of(diagnostics.begin(), diagnostics.end(),
                    [](const Diagnostic &d) { return d.isError(); }) ||
        compilation.hasIssuedErrors() || compilation.hasFatalErrors() ||
        root.topInstances.empty()) {
        if (ctx.collect(diagnostics, "compilation")) {
            report.checks["compilation"] = "failed";
            report.fail(2, "KL-ELAB",
                        report.local("No elaborated top module.", "トップを展開できません。"));
        }
        return;
    }
    for (const auto &assignment : opts.parameters) {
        auto name = assignment.substr(0, assignment.find('='));
        // Slang resolves hierarchical names as defparams and diagnoses
        // missing paths during elaboration. Only simple names use the top map.
        Diagnostics local;
        const auto &target = compilation.tryParseName(name, local);
        if (!local.empty() || (target.kind == syntax::SyntaxKind::IdentifierName &&
                               !topOverrideApplied(root, name))) {
            ctx.collect(diagnostics, "compilation");
            report.checks["compilation"] = "failed";
            report.fail(2, "KL-ELAB",
                        report.local("Cannot apply -G to the selected tops. Check the value "
                                     "parameter name, localparams and conflicting overrides: ",
                                     "選択したトップに -G を適用できません。値パラメーター名、"
                                     "localparam、指定の競合を確認してください: ") +
                            name);
            return;
        }
    }
    if (opts.profile == "mixed") {
        for (auto role : {"rtl", "tb"}) {
            if (opts.selects(role) &&
                std::none_of(report.inputRoles.begin(), report.inputRoles.end(),
                             [&](const auto &entry) { return entry.second == role; }))
                throw std::invalid_argument(std::string("no inputs classified as ") + role);
        }
    }
    if (!ctx.castTypes.empty())
        ctx.indexCasts(root);
    analysis::AnalysisOptions ao;
    ao.flags |= analysis::AnalysisFlags::CheckUnused;
    if (opts.selects("rtl"))
        ao.flags |= analysis::AnalysisFlags::CheckInstanceDrivers;
    analysis::AnalysisManager manager(ao);
    trackFlow(ctx, manager);
    manager.analyze(compilation);
    ignoreLoopIndices(ctx, root);
    orderDiagnostics(ctx, root);
    auto flow = manager.getDiagnostics();
    // A single constraint can have compiler warnings on its operands and a
    // flow warning on its operator. Match those exact locations across stages.
    for (const auto &d : flow)
        ctx.byLocation.emplace(d.location, &d);
    if (!opts.selects("rtl") && !opts.selects("tb"))
        report.checks["rules"] = "disabled";
    else {
        runRules(ctx, root, manager);
        report.checks["rules"] = "complete";
    }
    ctx.collect(diagnostics, "compilation");
    ctx.collect(flow, "analysis");
    if (!report.failure)
        runTidy(ctx, root, manager);
}

void analyze(Report &report) {
    const auto &opts = report.opts;
    report.checks["timeOrder"] = opts.timeOrder.empty() ? "disabled" : "skipped";
    analyzeOne(report);
    if (report.failure)
        return;
    if (!opts.timeOrder.empty()) {
        Options alternate(opts);
        alternate.sources = opts.timeOrder;
        alternate.timeOrder.clear();
        Report other(alternate);
        report.checks["timeOrder"] = "failed";
        analyzeOne(other);
        for (const auto &[name, digest] : other.inputs) {
            auto [it, added] = report.inputs.try_emplace(name, digest);
            if (!added && it->second != digest)
                throw std::invalid_argument("input changed between source orders: " + name);
        }
        if (!other.failure && report.sourceAliases != other.sourceAliases)
            throw std::invalid_argument("source alias changed between source orders");
        // Conditional preprocessing can reach different headers at the same
        // source path. Preserve the search results for both runs.
        for (auto &[name, edges] : other.includes)
            report.includes[name].merge(edges);
        report.externalLocations.merge(other.externalLocations);
        report.regions.merge(other.regions);
        if (other.failure) {
            report.fail(other.failure, "KL-TIME-ORDER",
                        report.local("Cannot analyze the alternate file order.",
                                     "比較先のファイル順で解析できませんでした。"));
            for (auto &f : other.findings) {
                if (f.at("severity") == "error") {
                    f["evidence"]["configuration"] = "alternate";
                    report.findings.push_back(std::move(f));
                }
            }
            return;
        }
        report.anchors.merge(other.anchors);
        compareDelays(report, other);
        report.checks["timeOrder"] = "complete";
    }
    if (opts.format != "text" || !opts.baseline.empty() || !opts.waivers.empty())
        report.applyPolicy();
}
} // namespace kl
