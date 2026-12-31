// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "kirima_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/SystemSubroutine.h>
#include <slang/ast/expressions/OperatorExpressions.h>

namespace kl {
using namespace slang;
using namespace slang::ast;

namespace {
// Keep receiver identity separate from the method's declaring class. A transaction
// subclass inherits recording control, while a user override has its own contract.
struct Method {
    const CallExpression *call;
    const SubroutineSymbol *method;
    const Symbol *receiver;
    std::string_view owner;

    bool is(std::string_view cls, std::string_view name, size_t args) const {
        return owner == cls && method->name == name && call->arguments().size() == args;
    }
};

std::optional<Method> bindMethod(const Expression &expr) {
    auto call = expr.unwrapImplicitConversions().as_if<CallExpression>();
    if (!call || call->isSystemCall() || !call->thisClass())
        return {};
    auto method = std::get<const SubroutineSymbol *>(call->subroutine);
    auto &object = call->thisClass()->unwrapImplicitConversions();
    if (!method || !method->getParentScope() || method->flags.has(MethodFlags::Static) ||
        method->subroutineKind != SubroutineKind::Function ||
        call->arguments().size() != method->getArguments().size() ||
        object.kind != ExpressionKind::NamedValue)
        return {};
    auto owner = method->getParentScope()->asSymbol().as_if<ClassType>();
    auto pkg = owner ? owner->getParentScope() : nullptr;
    auto var = object.getSymbolReference();
    if (!pkg || pkg->asSymbol().kind != SymbolKind::Package || pkg->asSymbol().name != "uvm_pkg" ||
        !var || var->kind != SymbolKind::Variable)
        return {};
    return Method{call, method, var, owner->name};
}

std::optional<uint32_t> argument(const Method &m, size_t i) {
    auto &expr = *m.call->arguments()[i];
    auto &raw = expr.unwrapImplicitConversions();
    if (!expr.type->isIntegral() || !raw.type->isIntegral())
        return {};
    EvalContext ctx(*m.method);
    auto original = raw.eval(ctx);
    if (!original.isInteger() || original.hasUnknown())
        return {};
    auto value = expr.eval(ctx);
    if (!value.isInteger() || value.hasUnknown())
        return {};
    return value.integer().as<uint32_t>();
}

void checkPair(const Method &a, const Method &b, const Report &report, AdviceList &result) {
    if (a.receiver != b.receiver || a.owner != b.owner)
        return;
    auto site = invocationRange(*b.call);
    if (report.opts.enabled("KL-UVM-019") && a.is("uvm_reg_item", "set_value_size", 1) &&
        (b.is("uvm_reg_item", "get_value", 1) || b.is("uvm_reg_item", "set_value", 2))) {
        auto size = argument(a, 0);
        auto index = argument(b, b.call->arguments().size() - 1);
        if (size && index && *index >= *size)
            result.push_back(
                {"KL-UVM-019",
                 site.start(),
                 report.local("This register item index is outside the size just set. Set the size "
                              "before access instead of relying on automatic growth.",
                              "直前に設定したレジスタ項目の要素数を添字が外れています。"
                              "自動拡張に頼らず、アクセス前に必要な要素数を設定してください。"),
                 {{"object", b.receiver->name},
                  {"method", b.method->name},
                  {"size", *size},
                  {"index", *index}},
                 {{a.call->sourceRange.start(), report.local("value array size", "要素数の設定")}},
                 site.end()});
    }
    if (report.opts.enabled("KL-UVM-021") &&
        (a.is("uvm_transaction", "accept_tr", 1) || a.is("uvm_transaction", "begin_tr", 2)) &&
        (b.is("uvm_transaction", "enable_recording", 1) ||
         b.is("uvm_transaction", "disable_recording", 0))) {
        result.push_back(
            {"KL-UVM-021",
             site.start(),
             report.local(
                 "Recording control follows accept_tr or begin_tr on the same transaction. "
                 "Change recording before acceptance or after end_tr.",
                 "同じトランザクションの accept_tr または begin_tr の直後に記録設定を"
                 "変更しています。受理前か end_tr の後に設定してください。"),
             {{"object", b.receiver->name}, {"method", b.method->name}, {"after", a.method->name}},
             {{a.call->sourceRange.start(), report.local("transaction state", "直前の状態変更")}},
             site.end()});
    }
}

// Only retain fresh, automatic queues that have not escaped. A first use can
// be a comparison inside $display. Do not assume evaluation order if the
// same queue occurs more than once in a statement.
using Empty = std::map<const Symbol *, SourceLocation>;
struct QueueUse : ASTVisitor<QueueUse, VisitFlags::Expressions> {
    const Empty &empty;
    explicit QueueUse(const Empty &e) : empty(e) {}
    struct Usage {
        unsigned refs = 0;
        const CallExpression *pop = nullptr;
    };
    std::map<const Symbol *, Usage> uses;

    void handle(const NamedValueExpression &expr) {
        if (empty.contains(&expr.symbol))
            ++uses[&expr.symbol].refs;
    }

    // Count references in conditional expressions as possible escapes, but
    // never assume that a pop in a short-circuited operand will be executed.
    bool conditional = false;
    void handle(const ConditionalExpression &expr) {
        const bool saved = conditional;
        conditional = true;
        visitDefault(expr);
        conditional = saved;
    }

    void handle(const BinaryExpression &expr) {
        expr.left().visit(*this);
        const bool saved = conditional;
        if (expr.op == BinaryOperator::LogicalAnd || expr.op == BinaryOperator::LogicalOr ||
            expr.op == BinaryOperator::LogicalImplication)
            conditional = true;
        expr.right().visit(*this);
        conditional = saved;
    }

    void handle(const CallExpression &call) {
        if (call.isSystemCall()) {
            call.visitExprsNoArgs(*this);
            const auto &sub = *std::get<1>(call.subroutine).subroutine;
            auto args = call.arguments();
            for (size_t i = 0; i < args.size(); ++i)
                if (!sub.isArgUnevaluated(i))
                    args[i]->visit(*this);
            return;
        }
        auto m = bindMethod(call);
        if (!conditional && m && empty.contains(m->receiver) &&
            (m->is("uvm_queue", "pop_front", 0) || m->is("uvm_queue", "pop_back", 0)))
            uses[m->receiver].pop = &call;
        visitDefault(call);
    }
};

void inspectQueues(const Expression &expr, const VariableSymbol *decl, Empty &empty,
                   AdviceList &result, const Report &report) {
    if (!empty.empty()) {
        QueueUse scan(empty);
        expr.visit(scan);
        for (auto &[var, use] : scan.uses) {
            if (use.refs != 1 || !use.pop) {
                empty.erase(var);
                continue;
            }
            auto site = invocationRange(*use.pop);
            result.push_back(
                {"KL-UVM-020",
                 site.start(),
                 report.local(
                     "This new uvm_queue is still empty. Check size before popping. "
                     "The returned default value may resemble valid data.",
                     "生成した uvm_queue が空のままです。取り出す前に size を確認してください。"
                     "空のときの戻り値を有効なデータと区別できない場合があります。"),
                 {{"queue", var->name}, {"method", use.pop->getSubroutineName()}, {"size", 0}},
                 {{empty.at(var), report.local("empty queue created", "空のキューを生成")}},
                 site.end()});
        }
    }
    if (!decl || decl->lifetime != VariableLifetime::Automatic)
        return;
    auto &init = expr.unwrapImplicitConversions();
    auto cls = init.type->getCanonicalType().as_if<ClassType>();
    if (init.kind == ExpressionKind::NewClass && cls && cls->genericClass &&
        cls->name == "uvm_queue" && &decl->getType().getCanonicalType() == cls)
        empty[decl] = init.sourceRange.start();
}

} // namespace

AdviceList inspectKirimaState(const StatementList &list, const Report &report) {
    AdviceList result;
    std::optional<Method> previous;
    Empty empty;
    const bool queue = report.opts.enabled("KL-UVM-020");
    for (auto stmt : list.list) {
        if (auto timed = stmt->as_if<TimedStatement>()) {
            // A method after a delay may establish state, never inherit it.
            previous.reset();
            empty.clear();
            stmt = &timed->stmt;
        }
        auto line = stmt->as_if<ExpressionStatement>();
        auto decl = stmt->as_if<VariableDeclStatement>();
        auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
        if (!expr) {
            previous.reset();
            if (!decl)
                empty.clear();
            continue;
        }
        if (queue)
            inspectQueues(*expr, decl ? &decl->symbol : nullptr, empty, result, report);
        if (auto assign = expr->as_if<AssignmentExpression>()) {
            if (!assign->isBlocking() || assign->timingControl || assign->isCompound() ||
                assign->left().kind != ExpressionKind::NamedValue) {
                previous.reset();
                continue;
            }
            expr = &assign->right();
        }
        auto current = bindMethod(*expr);
        if (current && previous)
            checkPair(*previous, *current, report, result);
        previous = current;
    }
    return result;
}
} // namespace kl
