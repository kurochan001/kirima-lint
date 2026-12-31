// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "verification.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const SubroutineSymbol *callee(const CallExpression &call) {
    return call.isSystemCall() ? nullptr : std::get<const SubroutineSymbol *>(call.subroutine);
}

const CallExpression *statementCall(const Statement &stmt) {
    auto line = sequenceBody(stmt).as_if<ExpressionStatement>();
    return line ? line->expr.as_if<CallExpression>() : nullptr;
}

bool uvmClass(const ClassType *cls, std::string_view name) {
    if (!cls || cls->name != name || !cls->getParentScope())
        return false;
    auto &pkg = cls->getParentScope()->asSymbol();
    return pkg.kind == SymbolKind::Package && pkg.name == "uvm_pkg";
}

bool uvmMethod(const CallExpression &call, std::string_view owner, std::string_view name) {
    auto method = callee(call);
    return method && method->name == name && method->getParentScope() &&
           uvmClass(method->getParentScope()->asSymbol().as_if<ClassType>(), owner) &&
           call.arguments().size() == method->getArguments().size();
}

// Plain variables and this.member identify a single object within a method.
// Two references like a.sqr and b.sqr can share a declaration but not an object.
const Symbol *object(const Expression &arg) {
    auto &expr = arg.unwrapImplicitConversions();
    if (auto member = expr.getThisMemberReference())
        return member;
    return expr.kind == ExpressionKind::NamedValue ? expr.getSymbolReference() : nullptr;
}

std::optional<int32_t> number(const Expression &expr, const Symbol &scope) {
    if (!expr.type->isIntegral())
        return {};
    EvalContext ctx(scope);
    auto n = expr.eval(ctx);
    if (!n.isInteger() || n.hasUnknown())
        return {};
    return n.integer().as<int32_t>();
}

// Accellera UVM 2020.3.2 reg sequences check whether the resource exists,
// including a resource set to zero. Test-specific exclusions are narrower.
bool registerSet(const CallExpression &call) {
    if (!uvmMethod(call, "uvm_resource_db", "set") || call.arguments().size() < 3)
        return false;
    auto method = callee(call);
    auto params = method->getArguments();
    auto &type = params[2]->getType();
    if (!method->getParentScope()->asSymbol().as<ClassType>().genericClass ||
        !method->flags.has(MethodFlags::Static) || !method->getReturnType().isVoid() ||
        !params[0]->getType().isString() || !params[1]->getType().isString() || !type.isScalar() ||
        type.isFourState() || type.isSigned())
        return false;
    auto scope = call.arguments()[0];
    EvalContext ctx(*method);
    auto text = scope->eval(ctx);
    if (text.isString())
        return text.str().starts_with("REG::");
    // Typical scope: {"REG::", r.get_full_name()}.
    auto concat = scope->unwrapImplicitConversions().as_if<ConcatenationExpression>();
    if (!concat || concat->operands().empty())
        return false;
    // A literal in a string concatenation is wrapped in a string conversion.
    EvalContext prefixCtx(*method);
    auto prefix = concat->operands().front()->eval(prefixCtx);
    return prefix.isString() && prefix.str().starts_with("REG::");
}

void exclusion(const CallExpression &call, const Report &report, AdviceList &out) {
    auto method = callee(call);
    if (!method || !method->getReturnType().isVoid())
        return;
    auto set = &call;
    if (!registerSet(call)) {
        // Follow one helper only when its first operation forwards the input
        // name unchanged to a bound resource setter, as in exclude(reg, name).
        auto params = method->getArguments();
        if (params.size() != 2 || call.arguments().size() != 2 ||
            params[1]->direction != ArgumentDirection::In || !params[1]->getType().isString() ||
            !uvmClass(params[0]->getType().getCanonicalType().as_if<ClassType>(), "uvm_reg") ||
            method->flags.has(MethodFlags::Virtual))
            return;
        auto body = &sequenceBody(method->getBody());
        if (auto list = body->as_if<StatementList>(); list && !list->list.empty())
            body = list->list.front();
        set = statementCall(*body);
        if (!set || !registerSet(*set) || object(*set->arguments()[1]) != params[1])
            return;
    }
    auto name = call.arguments()[1];
    EvalContext ctx(*method);
    auto text = name->eval(ctx);
    if (!text.isString() || text.str() != "NO_REG_TESTS")
        return;
    auto site = name->unwrapImplicitConversions().sourceRange;
    out.push_back(
        {"KL-UVM-022",
         site.start(),
         report.local("NO_REG_TESTS can skip multiple built-in register tests. Check the "
                      "scope, the reason for exclusion and the replacement tests.",
                      "NO_REG_TESTS で複数の組込みレジスタ試験が除外されます。"
                      "対象範囲、除外理由と代替試験を確認してください。"),
         {{"resource", "NO_REG_TESTS"}, {"scopePrefix", "REG::"}, {"viaHelper", set != &call}},
         {{set->arguments()[0]->sourceRange.start(),
           report.local("register resource scope", "レジスタの対象範囲")}},
         site.end()});
}

// A fresh standard sequencer starts in FIFO mode. For other handles require
// an explicit mode directly before the fork; configuration elsewhere is unknown.
const Symbol *fifo(const Statement &stmt) {
    if (auto decl = stmt.as_if<VariableDeclStatement>()) {
        auto &var = decl->symbol;
        auto init = var.getInitializer();
        auto cls = var.getType().getCanonicalType().as_if<ClassType>();
        if (init && init->unwrapImplicitConversions().kind == ExpressionKind::NewClass &&
            var.lifetime == VariableLifetime::Automatic &&
            (uvmClass(cls, "uvm_sequencer") || uvmClass(cls, "uvm_sequencer_base")))
            return &var;
        return nullptr;
    }
    auto set = statementCall(stmt);
    if (!set || !set->thisClass() || set->arguments().size() != 1 ||
        !uvmMethod(*set, "uvm_sequencer_base", "set_arbitration"))
        return nullptr;
    auto mode = object(*set->arguments().front());
    if (!mode || mode->kind != SymbolKind::EnumValue || mode->name != "UVM_SEQ_ARB_FIFO")
        return nullptr;
    return object(*set->thisClass());
}

void arbitration(const Statement &prior, const BlockStatement &fork, const Report &report,
                 AdviceList &out) {
    auto list = fork.body.as_if<StatementList>();
    auto sqr = fifo(prior);
    if (!list || !sqr)
        return;
    std::optional<int32_t> priority;
    const Expression *first = nullptr;
    const Symbol *sequence = nullptr;
    for (auto branch : list->list) {
        auto start = statementCall(*branch);
        if (!start || !start->thisClass() || !uvmMethod(*start, "uvm_sequence_base", "start") ||
            start->arguments().size() < 3 || object(*start->arguments()[0]) != sqr)
            continue;
        auto receiver = object(*start->thisClass());
        auto &arg = *start->arguments()[2];
        auto value = number(arg.unwrapImplicitConversions(), *callee(*start));
        if (!receiver || !value || *value < 0)
            continue;
        if (!priority) {
            first = &arg;
            priority = *value;
            sequence = receiver;
            continue;
        }
        if (sequence == receiver || *priority == *value)
            continue;
        auto site = arg.unwrapImplicitConversions().sourceRange;
        out.push_back(
            {"KL-UVM-024",
             site.start(),
             report.local("These sequences start with different priorities, but FIFO arbitration "
                          "uses request order. Check the sequencer's arbitration mode.",
                          "異なる優先度でシーケンスを開始していますが、FIFO 仲裁では要求の到着順で"
                          "選択します。シーケンサの仲裁モードを確認してください。"),
             {{"sequencer", sqr->name},
              {"mode", "UVM_SEQ_ARB_FIFO"},
              {"firstPriority", *priority},
              {"otherPriority", *value}},
             {{prior.sourceRange.start(), report.local("FIFO arbitration", "FIFO 仲裁")},
              {first->sourceRange.start(), report.local("first priority", "最初の優先度")}},
             site.end()});
        return;
    }
}

// Visited lists include fork branches. Only a sequential list establishes
// ordering between arbitration selection and the following fork.
struct Verification : ASTVisitor<Verification, VisitFlags::Statements> {
    const Report &report;
    AdviceList out;
    explicit Verification(const Report &r) : report(r) {}
    void handle(const ExpressionStatement &stmt) {
        if (report.opts.enabled("KL-UVM-022")) {
            if (auto call = stmt.expr.as_if<CallExpression>())
                exclusion(*call, report, out);
        }
    }
    void handle(const BlockStatement &block) {
        if (block.blockKind != StatementBlockKind::Sequential) {
            if (auto list = block.body.as_if<StatementList>()) {
                for (auto branch : list->list)
                    branch->visit(*this);
                return;
            }
        }
        visitDefault(block);
    }
    void handle(const StatementList &list) {
        if (report.opts.enabled("KL-UVM-024")) {
            for (size_t i = 1; i < list.list.size(); ++i) {
                auto fork = list.list[i]->as_if<BlockStatement>();
                if (fork && fork->blockKind != StatementBlockKind::Sequential)
                    arbitration(*list.list[i - 1], *fork, report, out);
            }
        }
        visitDefault(list);
    }
};

// Slang represents a built-in queue method's receiver as argument zero.
const Symbol *queue(const CallExpression &call, std::string_view name) {
    if (!call.isSystemCall() || call.getSubroutineName() != name || call.arguments().empty())
        return nullptr;
    auto &arg = *call.arguments()[0];
    auto type = arg.type->getCanonicalType().as_if<QueueType>();
    if (!type || type->maxBound)
        return nullptr;
    auto q = object(arg);
    if (q && (q->kind == SymbolKind::Variable || q->kind == SymbolKind::ClassProperty))
        return q;
    return nullptr;
}

const CallExpression *rhsCall(const Statement &stmt) {
    auto line = stmt.as_if<ExpressionStatement>();
    auto decl = stmt.as_if<VariableDeclStatement>();
    auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
    if (!expr)
        return nullptr;
    if (auto a = expr->as_if<AssignmentExpression>()) {
        if (!a->isBlocking() || a->isCompound() || a->timingControl)
            return nullptr;
        expr = &a->right();
    }
    return expr->unwrapImplicitConversions().as_if<CallExpression>();
}

// Restrict the pipeline pattern to a single local producer and consumer.
// Earlier references may hand the queue to another task. A fork can also
// launch a separate consumer that accesses it through the component.
struct OtherUse : ASTVisitor<OtherUse, VisitFlags::AllGood> {
    explicit OtherUse(const Symbol *queue) : q(queue) {}
    const Symbol *q;
    bool found = false;
    void handle(const NamedValueExpression &expr) { found |= &expr.symbol == q; }
    void handle(const MemberAccessExpression &expr) {
        found |= &expr.member == q;
        visitDefault(expr);
    }
    void handle(const VariableDeclStatement &decl) {
        if (auto init = decl.symbol.getInitializer())
            init->visit(*this);
    }
    void handle(const BlockStatement &block) {
        if (block.blockKind != StatementBlockKind::Sequential)
            found = true;
        else
            visitDefault(block);
    }
    bool any(std::span<const Statement *const> items) {
        for (auto item : items) {
            item->visit(*this);
            if (found)
                return true;
        }
        return false;
    }
};

bool consumes(const Statement &branch, const Symbol *q, const SubroutineSymbol &task) {
    auto pop = rhsCall(sequenceBody(branch));
    if (!pop)
        return false;
    if (auto helper = callee(*pop)) {
        // A direct call to the same class's comparison function may put
        // q.pop_front() in the initializer of its first local variable.
        if (helper->getParentScope() != task.getParentScope() ||
            helper->subroutineKind != SubroutineKind::Function ||
            helper->flags.has(MethodFlags::Virtual) || !helper->getArguments().empty() ||
            (pop->thisClass() && !pop->thisClass()->isThisHandle()))
            return false;
        auto body = &sequenceBody(helper->getBody());
        if (auto list = body->as_if<StatementList>(); list && !list->list.empty()) {
            if (OtherUse(q).any(list->list.subspan(1)))
                return false;
            body = list->list.front();
        }
        pop = rhsCall(*body);
    }
    return pop && queue(*pop, "pop_front") == q;
}

std::optional<int32_t> threshold(const ConditionalStatement &cond, const Symbol *q,
                                 const SubroutineSymbol &task) {
    if (cond.ifFalse || cond.conditions.size() != 1 || cond.conditions[0].pattern)
        return {};
    auto cmp = cond.conditions[0].expr->unwrapImplicitConversions().as_if<BinaryExpression>();
    if (!cmp ||
        (cmp->op != BinaryOperator::Equality && cmp->op != BinaryOperator::GreaterThanEqual))
        return {};
    auto size = cmp->left().unwrapImplicitConversions().as_if<CallExpression>();
    if (!size || queue(*size, "size") != q || !consumes(cond.ifTrue, q, task))
        return {};
    return number(cmp->right(), task);
}

const Statement *pipelineBody(const Statement &loop, const SubroutineSymbol &task) {
    if (auto rep = loop.as_if<RepeatLoopStatement>()) {
        if (number(rep->count, task).value_or(0) > 0)
            return &rep->body;
    }
    // Also recognize the common for (int i = 0; i < N; i++) form.
    auto iter = loop.as_if<ForLoopStatement>();
    // A declared index introduces an implicit block containing the declaration
    // followed by the actual loop.
    if (auto block = loop.as_if<StatementList>();
        block && block->list.size() == 2 &&
        block->list.front()->kind == StatementKind::VariableDeclaration)
        iter = block->list.back()->as_if<ForLoopStatement>();
    if (!iter || iter->loopVars.size() != 1 || !iter->stopExpr || iter->steps.size() != 1)
        return nullptr;
    auto index = iter->loopVars[0];
    auto init = index->getInitializer();
    auto cmp = iter->stopExpr->as_if<BinaryExpression>();
    auto step = iter->steps[0]->as_if<UnaryExpression>();
    if (!init || number(*init, task) != 0 || !cmp || cmp->op != BinaryOperator::LessThan ||
        object(cmp->left()) != index || number(cmp->right(), task).value_or(0) <= 0 || !step ||
        (step->op != UnaryOperator::Preincrement && step->op != UnaryOperator::Postincrement) ||
        object(step->operand()) != index)
        return nullptr;
    return &iter->body;
}

// Only the final, nonempty producer loop followed immediately by the drop.
// A separate drain, even via another task, deliberately breaks the pattern.
void pipeline(const SubroutineSymbol &task, const Report &report, AdviceList &out) {
    if (task.name != "run_phase" || task.subroutineKind != SubroutineKind::Task || !task.thisVar ||
        task.getArguments().size() != 1 || !task.getParentScope())
        return;
    auto owner = task.getParentScope()->asSymbol().as_if<ClassType>();
    while (owner && !uvmClass(owner, "uvm_component")) {
        auto base = owner->getBaseClass();
        owner = base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
    }
    if (!owner)
        return;
    auto list = sequenceBody(task.getBody()).as_if<StatementList>();
    if (!list || list->list.size() < 2)
        return;
    auto drop = statementCall(*list->list.back());
    if (!drop || !drop->thisClass() || !uvmMethod(*drop, "uvm_phase", "drop_objection") ||
        object(*drop->thisClass()) != task.getArguments()[0] || drop->arguments().empty() ||
        !drop->arguments()[0]->unwrapImplicitConversions().isThisHandle())
        return;
    auto loop = pipelineBody(sequenceBody(*list->list[list->list.size() - 2]), task);
    auto body = loop ? sequenceBody(*loop).as_if<StatementList>() : nullptr;
    if (!body || body->list.size() < 2)
        return;
    auto test = body->list.back()->as_if<ConditionalStatement>();
    if (!test)
        return;
    // A timing control can separate the enqueue and the comparison.
    auto pos = body->list.size() - 1;
    while (pos && body->list[pos - 1]->kind == StatementKind::Timed) {
        auto &delay = body->list[--pos]->as<TimedStatement>();
        if (delay.stmt.kind != StatementKind::Empty)
            return;
    }
    auto push = pos ? statementCall(*body->list[pos - 1]) : nullptr;
    auto q = push ? queue(*push, "push_back") : nullptr;
    if (!q)
        return;
    auto latency = threshold(*test, q, task);
    if (!latency || *latency <= 1 || OtherUse(q).any(list->list.first(list->list.size() - 2)) ||
        OtherUse(q).any(body->list.first(pos - 1)))
        return;

    auto site = invocationRange(*drop);
    out.push_back(
        {"KL-UVM-023",
         site.start(),
         report.local("This loop checks queued expectations only after filling the pipeline. "
                      "Check the remaining entries before dropping the objection.",
                      "パイプラインが埋まってから期待値を取り出すループです。"
                      "objection を解放する前にキューの残りを照合するか確認してください。"),
         {{"queue", q->name}, {"threshold", *latency}, {"consumer", "pop_front"}},
         {{push->sourceRange.start(), report.local("expectation enqueued", "期待値の追加")},
          {test->sourceRange.start(), report.local("comparison threshold", "照合を始める条件")}},
         site.end()});
}
} // namespace

AdviceList inspectVerificationUvm(const SubroutineSymbol &method, const Report &report) {
    Verification scan(report);
    if (report.opts.enabled("KL-UVM-022") || report.opts.enabled("KL-UVM-024"))
        method.getBody().visit(scan);
    if (report.opts.enabled("KL-UVM-023"))
        pipeline(method, report, scan.out);
    return std::move(scan.out);
}

AdviceList inspectVerificationUvm(const ProceduralBlockSymbol &block, const Report &report) {
    Verification scan(report);
    block.getBody().visit(scan);
    return std::move(scan.out);
}
} // namespace kl
