// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "evaluated.h"
#include "handbook.h"
#include "suite_checks.h"
#include <algorithm>
#include <slang/ast/EvalContext.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// A variable, or a part of it that is fixed during elaboration.
struct Part {
    struct Step {
        const Symbol *member = nullptr;
        int64_t low = 0;
        int64_t high = 0;
    };
    const Symbol *symbol = nullptr;
    std::vector<Step> steps;
    SourceRange range;
    bool variableIndex = false;
};

bool overlaps(const Part &a, const Part &b) {
    if (a.symbol != b.symbol)
        return false;
    for (size_t i = 0; i < std::min(a.steps.size(), b.steps.size()); ++i) {
        auto &x = a.steps[i], &y = b.steps[i];
        // Members of a union share their bits, so do not compare the names there.
        if (x.member || y.member) {
            if (x.member && y.member && x.member != y.member) {
                auto kind = x.member->getParentScope()->asSymbol().kind;
                return kind == SymbolKind::PackedUnionType || kind == SymbolKind::UnpackedUnionType;
            }
        } else if (x.high < y.low || y.high < x.low)
            return false;
    }
    return true;
}

// IEEE 1800-2023 9.2.2.2.1. The sensitivity list leaves out what the block
// writes itself. A read before that write gets the value of the previous run.
struct StaleReads {
    struct State {
        std::vector<Part> written;
        std::vector<Part> pending;
    };
    struct Found {
        Part read;
        SourceRange write;
    };
    const Scope &scope;
    std::vector<Found> found;
    std::set<const Symbol *> skipped;
    const Part *target = nullptr;
    bool timed = false;

    std::optional<int64_t> constant(const Expression &expr) const {
        EvalContext ctx(scope.asSymbol());
        auto value = expr.eval(ctx);
        return value.isInteger() ? value.integer().as<int64_t>() : std::nullopt;
    }

    bool locate(const Expression &expr, Part &part) const {
        auto &value = expr.unwrapImplicitConversions();
        if (auto named = value.as_if<NamedValueExpression>()) {
            if (named->symbol.kind != SymbolKind::Variable || !inModule(named->symbol))
                return false;
            part.symbol = &named->symbol;
            return true;
        }
        if (auto element = value.as_if<ElementSelectExpression>()) {
            if (!locate(element->value(), part))
                return false;
            auto index = constant(element->selector());
            part.variableIndex |= !index;
            if (index)
                part.steps.push_back({nullptr, *index, *index});
            return true;
        }
        if (auto select = value.as_if<RangeSelectExpression>()) {
            if (!locate(select->value(), part))
                return false;
            auto left = constant(select->left()), right = constant(select->right());
            part.variableIndex |= !left || !right;
            if (left && right) {
                auto kind = select->getSelectionKind();
                if (kind == RangeSelectionKind::IndexedUp)
                    right = *left + *right - 1;
                else if (kind == RangeSelectionKind::IndexedDown)
                    right = *left - *right + 1;
                part.steps.push_back({nullptr, std::min(*left, *right), std::max(*left, *right)});
            }
            return true;
        }
        if (auto member = value.as_if<MemberAccessExpression>()) {
            if (!locate(member->value(), part))
                return false;
            part.steps.push_back({&member->member, 0, 0});
            return true;
        }
        return false;
    }

    void read(Part part, State &state) {
        if (part.variableIndex) {
            skipped.insert(part.symbol);
            return;
        }
        // KL-RTL-005 covers a target on its own right-hand side.
        if (target && overlaps(part, *target))
            return;
        auto same = [&](const Part &item) { return overlaps(item, part); };
        if (std::ranges::none_of(state.written, same))
            state.pending.push_back(std::move(part));
    }

    void write(Part part, State &state) {
        if (part.variableIndex) {
            skipped.insert(part.symbol);
            return;
        }
        for (auto &item : state.pending)
            if (overlaps(item, part))
                found.push_back({item, part.range});
        std::erase_if(state.pending, [&](const Part &item) { return overlaps(item, part); });
        state.written.push_back(std::move(part));
    }

    struct Scan : ASTVisitor<Scan, VisitFlags::Expressions> {
        StaleReads &owner;
        State &state;
        Scan(StaleReads &owner, State &state) : owner(owner), state(state) {}
        template <typename T> void part(const T &expr) {
            Part item;
            item.range = expr.sourceRange;
            if (owner.locate(expr, item))
                owner.read(std::move(item), state);
            else if constexpr (!std::is_same_v<T, NamedValueExpression>)
                visitDefault(expr);
        }
        void handle(const NamedValueExpression &expr) { part(expr); }
        void handle(const MemberAccessExpression &expr) { part(expr); }
        void handle(const ElementSelectExpression &expr) {
            part(expr);
            expr.selector().visit(*this);
        }
        void handle(const RangeSelectExpression &expr) {
            part(expr);
            expr.left().visit(*this);
            expr.right().visit(*this);
        }
        void handle(const AssignmentExpression &expr) { owner.assign(expr, state); }
        void handle(const CallExpression &call) {
            if (call.isSystemCall()) {
                // $display and similar tasks do not decide a value.
                if (!call.type->isVoid())
                    visitEvaluated(call, *this);
                return;
            }
            visitDefault(call);
            owner.sideEffects(*std::get<const SubroutineSymbol *>(call.subroutine));
        }
    };

    // A subroutine can assign the variable first. Do not guess the order there.
    void sideEffects(const SubroutineSymbol &method) {
        struct Targets : ASTVisitor<Targets, VisitFlags::AllGood> {
            StaleReads &owner;
            explicit Targets(StaleReads &owner) : owner(owner) {}
            void handle(const AssignmentExpression &expr) {
                Part part;
                if (owner.locate(expr.left(), part))
                    owner.skipped.insert(part.symbol);
                visitDefault(expr);
            }
        } targets(*this);
        method.getBody().visit(targets);
    }

    void targets(const Expression &left, State &state) {
        if (auto list = left.as_if<ConcatenationExpression>()) {
            for (auto item : list->operands())
                targets(*item, state);
            return;
        }
        Part part;
        part.range = left.sourceRange;
        if (locate(left, part))
            write(std::move(part), state);
    }

    void assign(const AssignmentExpression &expr, State &state) {
        Part own;
        auto saved = target;
        if (locate(expr.left(), own) && !own.variableIndex)
            target = &own;
        Scan scan(*this, state);
        expr.right().visit(scan);
        target = saved;
        // A nonblocking update happens after the block has suspended.
        if (!expr.isNonBlocking())
            targets(expr.left(), state);
        else if (own.symbol)
            skipped.insert(own.symbol);
    }

    void evaluate(const Expression &expr, State &state) {
        Scan scan(*this, state);
        expr.visit(scan);
    }

    // Both branches share what came before them, so keep one copy of each part.
    static void merge(std::vector<Part> &all, const std::vector<Part> &more) {
        for (auto &item : more)
            if (std::ranges::none_of(all, [&](const Part &part) {
                    return part.symbol == item.symbol && part.range == item.range;
                }))
                all.push_back(item);
    }

    void arm(const Statement *stmt, State state, State &merged) {
        if (stmt)
            walk(*stmt, state);
        merge(merged.written, state.written);
        merge(merged.pending, state.pending);
    }

    void walk(const Statement &stmt, State &state) {
        if (auto list = stmt.as_if<StatementList>()) {
            for (auto item : list->list)
                walk(*item, state);
        } else if (auto block = stmt.as_if<BlockStatement>()) {
            walk(block->body, state);
        } else if (auto line = stmt.as_if<ExpressionStatement>()) {
            evaluate(line->expr, state);
        } else if (auto decl = stmt.as_if<VariableDeclStatement>()) {
            if (auto init = decl->symbol.getInitializer())
                evaluate(*init, state);
        } else if (auto cond = stmt.as_if<ConditionalStatement>()) {
            for (auto &item : cond->conditions)
                evaluate(*item.expr, state);
            State merged;
            arm(&cond->ifTrue, state, merged);
            arm(cond->ifFalse, state, merged);
            state = std::move(merged);
        } else if (auto sel = stmt.as_if<CaseStatement>()) {
            evaluate(sel->expr, state);
            State merged;
            for (auto &item : sel->items) {
                for (auto expr : item.expressions)
                    evaluate(*expr, state);
                arm(item.stmt, state, merged);
            }
            arm(sel->defaultCase, state, merged);
            state = std::move(merged);
        } else if (auto loop = stmt.as_if<ForLoopStatement>()) {
            for (auto expr : loop->initializers)
                evaluate(*expr, state);
            if (loop->stopExpr)
                evaluate(*loop->stopExpr, state);
            walk(loop->body, state);
            for (auto expr : loop->steps)
                evaluate(*expr, state);
        } else if (auto loop = stmt.as_if<ForeachLoopStatement>()) {
            walk(loop->body, state);
        } else if (auto loop = stmt.as_if<RepeatLoopStatement>()) {
            evaluate(loop->count, state);
            walk(loop->body, state);
        } else if (auto loop = stmt.as_if<WhileLoopStatement>()) {
            evaluate(loop->cond, state);
            walk(loop->body, state);
        } else if (auto check = stmt.as_if<ImmediateAssertionStatement>()) {
            // The action blocks do not add to the sensitivity list.
            evaluate(check->cond, state);
        } else if (stmt.as_if<TimedStatement>() || stmt.as_if<WaitStatement>())
            timed = true;
    }
};

const Statement *combinational(const ProceduralBlockSymbol &block, std::string_view &name) {
    auto &body = block.getBody();
    if (block.procedureKind == ProceduralBlockKind::AlwaysComb) {
        name = "always_comb";
        return &body;
    }
    if (block.procedureKind == ProceduralBlockKind::AlwaysLatch) {
        name = "always_latch";
        return &body;
    }
    auto wait = body.as_if<TimedStatement>();
    if (block.procedureKind != ProceduralBlockKind::Always || !wait ||
        wait->timing.kind != TimingControlKind::ImplicitEvent)
        return nullptr;
    name = "always @*";
    return &wait->stmt;
}
} // namespace

AdviceList inspectStaleReads(const ProceduralBlockSymbol &block, const Report &report) {
    std::string_view name;
    auto body = block.isFromAssertion ? nullptr : combinational(block, name);
    if (!body)
        return {};
    StaleReads scan{*block.getParentScope(), {}, {}, nullptr, false};
    StaleReads::State state;
    scan.walk(*body, state);
    if (scan.timed)
        return {};
    AdviceList result;
    std::set<const Symbol *> reported;
    for (auto &[read, write] : scan.found) {
        if (scan.skipped.contains(read.symbol) || !reported.insert(read.symbol).second)
            continue;
        result.push_back(
            {"KL-RTL-066",
             read.range.start(),
             report.local("This block assigns the value only after this read, and that assignment "
                          "does not run the block again. The read gets the value of the previous "
                          "run. Assign it first.",
                          "この値への代入は、読んだ後にあります。その代入ではブロックが"
                          "再実行されないため、前回の実行で残った値を読みます。"
                          "代入を先に書いてください。"),
             {{"variable", read.symbol->name}, {"process", name}},
             {{write.start(), report.local("later assignment", "後にある代入")},
              {read.symbol->location, report.local("declaration", "宣言")}},
             read.range.end()});
    }
    return result;
}

// IEEE 1800-2023 5.7.1 and 6.20.2. A parameter without a type takes the size of
// its value. An unbased unsized literal has one bit there, and the fill does not
// happen again where a wider context uses the parameter.
AdviceList inspectFillParameter(const ConversionExpression &expr, const Report &report) {
    if (!expr.isImplicit() || !expr.type->isIntegral())
        return {};
    auto named = expr.operand().as_if<NamedValueExpression>();
    auto param = named ? named->symbol.as_if<ParameterSymbol>() : nullptr;
    auto syntax = param ? param->getDeclaredType()->getTypeSyntax() : nullptr;
    auto implicit = syntax ? syntax->as_if<syntax::ImplicitTypeSyntax>() : nullptr;
    if (!implicit || implicit->signing || !implicit->dimensions.empty())
        return {};
    auto init = param->getInitializer();
    auto literal =
        init ? init->unwrapImplicitConversions().as_if<UnbasedUnsizedIntegerLiteral>() : nullptr;
    const uint64_t from = param->getType().getBitWidth(), to = expr.type->getBitWidth();
    // Zero keeps its value when it is extended.
    if (!literal || from != 1 || to <= from || exactlyEqual(literal->getLiteralValue(), logic_t(0)))
        return {};
    const std::string fill = "'" + std::string(1, literal->getLiteralValue().toChar());
    return {{"KL-RTL-067",
             named->sourceRange.start(),
             report.local("This parameter has no type, so " + fill +
                              " becomes one bit and is extended with zeros here. Give the "
                              "parameter a type or a range.",
                          "型のないパラメーターに入れた " + fill +
                              " は 1 ビットになり、ここでは上位が 0 で拡張されます。"
                              "パラメーターに型か範囲を付けてください。"),
             {{"parameter", param->name},
              {"literal", fill},
              {"parameterWidth", from},
              {"targetWidth", to}},
             {{param->location, report.local("parameter without a type", "型のない宣言")}},
             named->sourceRange.end()}};
}
} // namespace kl
