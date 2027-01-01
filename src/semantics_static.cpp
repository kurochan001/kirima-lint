// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "semantics.h"
#include <algorithm>
#include <set>
#include <slang/ast/ASTVisitor.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
bool procedural(const Scope *scope) {
    if (!scope)
        return false;
    auto kind = scope->asSymbol().kind;
    return kind == SymbolKind::StatementBlock || kind == SymbolKind::ProceduralBlock ||
           kind == SymbolKind::Subroutine;
}

// The first value in an initializer that can change after time zero.
struct Source : ASTVisitor<Source, VisitFlags::Expressions> {
    std::string name;
    SourceRange range;
    void found(std::string_view text, SourceRange at) {
        if (name.empty()) {
            name = text;
            range = at;
        }
    }
    void value(const ValueSymbol &symbol, SourceRange at) {
        auto var = symbol.as_if<VariableSymbol>();
        if (symbol.kind == SymbolKind::Net ||
            (var && !var->flags.has(VariableFlags::Const) && !var->name.empty() &&
             var->kind != SymbolKind::Iterator))
            found(symbol.name, at);
    }
    void handle(const NamedValueExpression &expr) { value(expr.symbol, expr.sourceRange); }
    void handle(const HierarchicalValueExpression &expr) { value(expr.symbol, expr.sourceRange); }
    void handle(const CallExpression &call) {
        if (call.isSystemCall()) {
            auto callee = call.getSubroutineName();
            if (callee == "$time" || callee == "$stime" || callee == "$realtime")
                return found(callee, call.sourceRange);
            // These read a type or a shape, not the current value.
            for (auto query : {"$bits", "$typename", "$size", "$left", "$right", "$low", "$high",
                               "$dimensions", "$unpacked_dimensions", "$increment"})
                if (callee == query)
                    return;
        }
        visitDefault(call);
    }
};
} // namespace

// IEEE 1800-2023 6.21 and 10.5. A static variable in a procedure is initialized
// once, before any initial or always procedure starts. The order among static
// initializers is not defined, so reading another variable here is fragile.
AdviceList inspectStaticInit(const VariableSymbol &var, const Report &report) {
    auto init = var.getInitializer();
    if (!init || var.kind != SymbolKind::Variable || var.lifetime != VariableLifetime::Static ||
        var.flags.has(VariableFlags::Const) || !procedural(var.getParentScope()))
        return {};
    Source source;
    init->visit(source);
    if (source.name.empty())
        return {};
    return {{"KL-TB-033",
             source.range.start(),
             report.local("This static initializer runs once before time zero, so it does not read "
                          "the value at this point of the procedure. Use automatic or a separate "
                          "assignment.",
                          "この静的変数の初期値は時刻 0 より前に一度だけ評価され、"
                          "この行を実行する時点の値を読みません。automatic "
                          "を付けるか、代入文に分けてください。"),
             {{"variable", var.name}, {"source", source.name}, {"lifetime", "static"}},
             {{var.location, report.local("static variable", "静的変数の宣言")}},
             source.range.end()}};
}

namespace {
bool inside(SourceRange inner, SourceRange outer) {
    return inner.start() >= outer.start() && inner.end() <= outer.end();
}

// IEEE 1800-2023 13.3.1 and 13.4.2. Recursive calls of a static subroutine
// share the arguments and locals. Report only if one of them is still needed
// after the call, or is read in the same expression or loop.
struct Recursion : ASTVisitor<Recursion, VisitFlags::AllGood> {
    const SubroutineSymbol &method;
    // A plain assignment of a whole variable. Its value reaches a later read if
    // both are in the same branch.
    struct Write {
        const Symbol *symbol;
        SourceRange range;
        SourceRange branch;
    };
    struct Call {
        const CallExpression *expr;
        SourceRange region;
        // Assignments that take the result, and variables for output arguments.
        std::vector<Write> results;
        std::set<const Symbol *> outputs;
    };
    struct Read {
        const Symbol *symbol;
        SourceRange range;
    };
    std::vector<Call> calls;
    std::vector<Read> reads;
    std::vector<Write> writes;
    std::vector<Write> targets;
    SourceRange region;
    SourceRange branch;
    bool inLoop = false;
    explicit Recursion(const SubroutineSymbol &method) : method(method) {}

    template <typename T> void loop(const T &stmt) {
        auto saved = std::tuple{region, branch, inLoop};
        if (!inLoop)
            region = stmt.sourceRange;
        branch = stmt.sourceRange;
        inLoop = true;
        visitDefault(stmt);
        std::tie(region, branch, inLoop) = saved;
    }
    void arm(const Statement *stmt) {
        if (!stmt)
            return;
        auto saved = branch;
        branch = stmt->sourceRange;
        stmt->visit(*this);
        branch = saved;
    }
    void handle(const ConditionalStatement &stmt) {
        for (auto &condition : stmt.conditions)
            condition.expr->visit(*this);
        arm(&stmt.ifTrue);
        arm(stmt.ifFalse);
    }
    void handle(const CaseStatement &stmt) {
        stmt.expr.visit(*this);
        for (auto &item : stmt.items) {
            for (auto expr : item.expressions)
                expr->visit(*this);
            arm(item.stmt);
        }
        arm(stmt.defaultCase);
    }
    void handle(const ForLoopStatement &stmt) { loop(stmt); }
    void handle(const ForeachLoopStatement &stmt) { loop(stmt); }
    void handle(const RepeatLoopStatement &stmt) { loop(stmt); }
    void handle(const WhileLoopStatement &stmt) { loop(stmt); }
    void handle(const DoWhileLoopStatement &stmt) { loop(stmt); }
    void handle(const ForeverLoopStatement &stmt) { loop(stmt); }
    template <typename T> void line(const T &stmt) {
        auto saved = region;
        if (!inLoop)
            region = stmt.sourceRange;
        visitDefault(stmt);
        region = saved;
    }
    void handle(const ExpressionStatement &stmt) { line(stmt); }
    void handle(const ReturnStatement &stmt) { line(stmt); }
    void handle(const VariableDeclStatement &stmt) {
        line(stmt);
        if (auto init = stmt.symbol.getInitializer())
            init->visit(*this);
    }
    void handle(const AssignmentExpression &expr) {
        // A plain target is overwritten, so its shared old value is not needed.
        auto target = plainTarget(expr);
        if (!target) {
            expr.left().visit(*this);
            expr.right().visit(*this);
            return;
        }
        Write write{target, expr.sourceRange, branch};
        if (!expr.isNonBlocking())
            targets.push_back(write);
        expr.right().visit(*this);
        if (!expr.isNonBlocking()) {
            targets.pop_back();
            writes.push_back(write);
        }
    }
    static const Symbol *plainTarget(const AssignmentExpression &expr) {
        auto &left = expr.left().unwrapImplicitConversions();
        return expr.isCompound() || left.kind != ExpressionKind::NamedValue
                   ? nullptr
                   : &left.as<NamedValueExpression>().symbol;
    }
    void handle(const CallExpression &call) {
        if (!call.isSystemCall() && std::get<const SubroutineSymbol *>(call.subroutine) == &method) {
            Call item{&call, region.start() ? region : call.sourceRange, targets, {}};
            for (auto arg : call.arguments())
                if (auto copy = arg->as_if<AssignmentExpression>())
                    if (auto target = plainTarget(*copy))
                        item.outputs.insert(target);
            calls.push_back(std::move(item));
        }
        visitDefault(call);
    }
    void handle(const NamedValueExpression &expr) {
        auto var = expr.symbol.as_if<VariableSymbol>();
        if (!var || var->lifetime != VariableLifetime::Static || var == method.returnValVar)
            return;
        for (auto scope = var->getParentScope(); scope;
             scope = scope->asSymbol().getParentScope())
            if (&scope->asSymbol() == &method) {
                reads.push_back({var, expr.sourceRange});
                return;
            }
    }
    // The variable got a new value after this call returned and before the read.
    bool replaced(const Call &call, const Read &read) const {
        auto site = call.expr->sourceRange;
        return call.outputs.contains(read.symbol) ||
               std::ranges::any_of(call.results,
                                   [&](auto &write) {
                                       return write.symbol == read.symbol &&
                                              !inside(read.range, write.range);
                                   }) ||
               std::ranges::any_of(writes, [&](auto &write) {
                   return write.symbol == read.symbol && write.range.start() >= site.end() &&
                          write.range.end() <= read.range.start() &&
                          (!write.branch.start() || inside(read.range, write.branch));
               });
    }
};
} // namespace

AdviceList inspectStaticRecursion(const SubroutineSymbol &method, const Report &report) {
    auto scope = method.getParentScope();
    if (method.defaultLifetime != VariableLifetime::Static || !scope ||
        scope->asSymbol().kind == SymbolKind::ClassType)
        return {};
    Recursion body(method);
    method.getBody().visit(body);
    for (auto &call : body.calls) {
        auto site = call.expr->sourceRange;
        for (auto &read : body.reads) {
            if (inside(read.range, site) || body.replaced(call, read) ||
                (read.range.start() < site.end() && !inside(read.range, call.region)))
                continue;
            auto span = invocationRange(*call.expr);
            return {{"KL-TB-034",
                     span.start(),
                     report.local("This static subroutine calls itself, so every call shares its "
                                  "arguments and variables. Declare it automatic.",
                                  "静的なサブルーチンの再帰では、引数と変数をすべての呼び出しが"
                                  "共有します。automatic を付けて宣言してください。"),
                     {{"subroutine", method.name},
                      {"shared", read.symbol->name},
                      {"lifetime", "static"}},
                     {{method.location, report.local("static declaration", "静的な宣言")},
                      {read.range.start(),
                       report.local("shared value needed here", "共有される値の参照")}},
                     span.end()}};
        }
    }
    return {};
}

namespace {
// Follow y -> a through the continuous assignments of one module body.
struct Drivers {
    std::map<const Symbol *, std::set<const Symbol *>> sources;
    std::map<const Symbol *, SourceLocation> sites;

    bool depends(const Symbol *net, const Symbol *source, std::set<const Symbol *> &seen) const {
        auto it = sources.find(net);
        if (it == sources.end() || !seen.insert(net).second)
            return false;
        for (auto item : it->second)
            if (item == source || depends(item, source, seen))
                return true;
        return false;
    }
};

struct Names : ASTVisitor<Names, VisitFlags::Expressions> {
    std::set<const Symbol *> symbols;
    void handle(const NamedValueExpression &expr) { symbols.insert(&expr.symbol); }
};

const Symbol *baseName(const Expression &expr) {
    auto &value = expr.unwrapImplicitConversions();
    if (value.kind == ExpressionKind::NamedValue)
        return value.getSymbolReference();
    if (auto element = value.as_if<ElementSelectExpression>())
        return baseName(element->value());
    if (auto range = value.as_if<RangeSelectExpression>())
        return baseName(range->value());
    if (auto member = value.as_if<MemberAccessExpression>())
        return baseName(member->value());
    return nullptr;
}

struct Members : ASTVisitor<Members, VisitFlags::AllGood> {
    Drivers drivers;
    std::vector<const Statement *> processes;
    void handle(const InstanceSymbol &) {}
    void handle(const ClassType &) {}
    void handle(const GenericClassDefSymbol &) {}
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            visitDefault(block);
    }
    void drive(const Symbol &net, const Expression &value, SourceLocation site) {
        Names names;
        value.visit(names);
        drivers.sources[&net].merge(names.symbols);
        drivers.sites.try_emplace(&net, site);
    }
    void handle(const ContinuousAssignSymbol &assign) {
        auto expr = assign.getAssignment().as_if<AssignmentExpression>();
        auto net = expr ? baseName(expr->left()) : nullptr;
        if (net && !assign.getDelay())
            drive(*net, expr->right(), expr->sourceRange.start());
    }
    void handle(const NetSymbol &net) {
        if (auto init = net.getInitializer(); init && !net.getDelay())
            drive(net, *init, net.location);
    }
    void handle(const ProceduralBlockSymbol &block) {
        if (block.procedureKind == ProceduralBlockKind::Initial && !block.isFromAssertion)
            processes.push_back(&block.getBody());
    }
    void handle(const SubroutineSymbol &method) {
        if (method.subroutineKind == SubroutineKind::Task)
            processes.push_back(&method.getBody());
    }
};

// IEEE 1800-2023 4.7 and 4.9.1. A continuous assignment is a process of its
// own. Its new value need not be visible to the statement after a write.
struct NetReads : ASTVisitor<NetReads, VisitFlags::AllGood> {
    const Drivers &drivers;
    const Report &report;
    AdviceList &result;
    std::map<const Symbol *, SourceLocation> written;
    bool waited = false;
    NetReads(const Drivers &drivers, const Report &report, AdviceList &result)
        : drivers(drivers), report(report), result(result) {}

    void wait() {
        written.clear();
        waited = true;
    }
    void handle(const TimedStatement &stmt) {
        wait();
        stmt.stmt.visit(*this);
    }
    void handle(const WaitStatement &stmt) {
        wait();
        stmt.stmt.visit(*this);
    }
    void handle(const WaitForkStatement &) { wait(); }
    void handle(const WaitOrderStatement &) { wait(); }
    void handle(const BlockStatement &block) {
        if (block.blockKind == StatementBlockKind::Sequential) {
            visitDefault(block);
            return;
        }
        // The order among the branches and the parent is open.
        wait();
        if (auto list = block.body.as_if<StatementList>()) {
            for (auto stmt : list->list) {
                stmt->visit(*this);
                wait();
            }
        } else
            block.body.visit(*this);
        wait();
    }
    // A write in one arm may not have happened in the other.
    void handle(const ConditionalStatement &stmt) {
        for (auto &cond : stmt.conditions)
            cond.expr->visit(*this);
        const auto before = written;
        const bool outer = std::exchange(waited, false);
        stmt.ifTrue.visit(*this);
        written = before;
        if (stmt.ifFalse)
            stmt.ifFalse->visit(*this);
        written = before;
        if (waited)
            written.clear();
        waited = waited || outer;
    }
    void handle(const CaseStatement &stmt) {
        stmt.expr.visit(*this);
        const auto before = written;
        const bool outer = std::exchange(waited, false);
        for (auto &item : stmt.items) {
            item.stmt->visit(*this);
            written = before;
        }
        if (stmt.defaultCase)
            stmt.defaultCase->visit(*this);
        written = before;
        if (waited)
            written.clear();
        waited = waited || outer;
    }
    void handle(const ImmediateAssertionStatement &stmt) {
        if (!stmt.isDeferred)
            visitDefault(stmt);
    }
    void handle(const ConcurrentAssertionStatement &) {}
    // force and release name a net without reading it.
    void handle(const ProceduralAssignStatement &) {}
    void handle(const ProceduralDeassignStatement &) {}
    void handle(const AssignmentExpression &expr) {
        expr.right().visit(*this);
        if (expr.timingControl && expr.isBlocking())
            return wait();
        if (auto target = baseName(expr.left()); target && expr.isBlocking())
            written.try_emplace(target, expr.sourceRange.start());
    }
    void handle(const CallExpression &call) {
        auto name = call.getSubroutineName();
        // These read their arguments at the end of the time step.
        if (call.isSystemCall() &&
            (name.starts_with("$strobe") || name.starts_with("$monitor") ||
             name.starts_with("$fstrobe") || name.starts_with("$fmonitor")))
            return;
        visitDefault(call);
        if (!call.isSystemCall() && call.getSubroutineKind() == SubroutineKind::Task)
            wait();
    }
    void handle(const NamedValueExpression &expr) {
        for (auto &[source, site] : written) {
            std::set<const Symbol *> seen;
            if (!drivers.depends(&expr.symbol, source, seen))
                continue;
            result.push_back(
                {"KL-TB-035",
                 expr.sourceRange.start(),
                 report.local("This reads a continuously assigned value in the same time step as "
                              "the write to its input. Wait before checking it.",
                              "入力に書き込んだ直後に、連続代入の結果を読んでいます。"
                              "更新前の値になり得るため、時間を進めてから確認してください。"),
                 {{"output", expr.symbol.name}, {"input", source->name}},
                 {{site, report.local("input written here", "入力への書き込み")},
                  {drivers.sites.at(&expr.symbol),
                   report.local("continuous assignment", "連続代入")}},
                 expr.sourceRange.end()});
            // One report for each output is enough until the next write.
            std::erase_if(written, [&](const auto &entry) {
                std::set<const Symbol *> visited;
                return drivers.depends(&expr.symbol, entry.first, visited);
            });
            return;
        }
    }
};
} // namespace

AdviceList inspectNetReads(const InstanceBodySymbol &body, const Report &report) {
    Members members;
    for (auto &member : body.members())
        member.visit(members);
    AdviceList result;
    if (!members.drivers.sources.empty())
        for (auto process : members.processes) {
            NetReads reads(members.drivers, report, result);
            process->visit(reads);
        }
    return result;
}
} // namespace kl
