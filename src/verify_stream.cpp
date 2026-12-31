// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "verification.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/ast/EvalContext.h>
#include <slang/ast/symbols/BlockSymbols.h>
#include <slang/ast/symbols/ClassSymbols.h>
#include <slang/ast/symbols/InstanceSymbols.h>
#include <slang/ast/types/AllTypes.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// IEEE 1800-2023 11.4.14.1 and 11.4.14.4. A null handle contributes
// no bits, including when the source array is sliced with "with".
struct Slots {
    std::map<int32_t, bool> present;
    bool inferDefault = false;
};
using State = std::map<const VariableSymbol *, Slots>;

const VariableSymbol *variable(const Expression &expr) {
    auto &v = expr.unwrapImplicitConversions();
    auto ref = v.kind == ExpressionKind::NamedValue ? v.getSymbolReference() : nullptr;
    return ref && ref->kind == SymbolKind::Variable ? &ref->as<VariableSymbol>() : nullptr;
}

struct Invalidate : ASTVisitor<Invalidate, VisitFlags::Expressions> {
    State &known;
    bool &initial;
    Invalidate(State &known, bool &initial) : known(known), initial(initial) {}
    void handle(const CallExpression &call) {
        if (!call.isSystemCall()) {
            // A task can fill a slot without taking the array as an argument.
            known.clear();
            initial = false;
        } else
            visitDefault(call);
    }
    void handle(const NamedValueExpression &v) {
        if (auto var = variable(v);
            var && (var->getType().isClass() || var->getType().getCanonicalType().kind ==
                                                    SymbolKind::FixedSizeUnpackedArrayType))
            known[var] = {};
    }
};

// Only infer initial null slots at entry to a single initial process, on
// ordinary uninitialized variables. Explicit null writes work in other lists.
bool inferNull(const ProceduralBlockSymbol *process, const StatementList &list) {
    if (!process || process->procedureKind != ProceduralBlockKind::Initial ||
        &sequenceBody(process->getBody()) != &list || !process->getParentScope())
        return false;
    for (auto &other : process->getParentScope()->membersOfType<ProceduralBlockSymbol>())
        if (&other != process)
            return false;
    // A static initializer may call a function that fills other variables.
    State unused;
    bool initial = true;
    Invalidate invalidate(unused, initial);
    for (auto &var : process->getParentScope()->membersOfType<VariableSymbol>()) {
        if (auto init = var.getInitializer(); init && var.lifetime == VariableLifetime::Static)
            init->visit(invalidate);
        if (!initial)
            return false;
    }
    return true;
}

bool track(const AssignmentExpression &a, State &known, bool &allowInitial) {
    auto &rhs = a.right().unwrapImplicitConversions();
    if (rhs.kind != ExpressionKind::NewClass && rhs.kind != ExpressionKind::NullLiteral)
        return false;
    auto element = a.left().as_if<ElementSelectExpression>();
    auto var = variable(element ? element->value() : a.left());
    if (!var || !a.left().type->isClass())
        return false;
    int32_t index = 0;
    if (element) {
        if (var->getType().getCanonicalType().kind != SymbolKind::FixedSizeUnpackedArrayType)
            return false;
        EvalContext context(*var);
        auto i = element->selector().eval(context);
        auto value = i.isInteger() ? i.integer().as<int32_t>() : std::nullopt;
        if (!value || !var->getType().getFixedRange().containsPoint(*value))
            return false;
        index = *value;
    }
    // Account for helper calls in the arguments before recording the new handle.
    if (auto alloc = rhs.as_if<NewClassExpression>(); alloc && alloc->constructorCall()) {
        if (auto ctor = alloc->constructorCall()->as_if<CallExpression>()) {
            Invalidate invalidate(known, allowInitial);
            for (auto arg : ctor->arguments())
                arg->visit(invalidate);
        }
    }
    auto [it, fresh] = known.try_emplace(var);
    if (fresh)
        it->second.inferDefault = allowInitial && !var->getInitializer();
    it->second.present[index] = rhs.kind == ExpressionKind::NewClass;
    return true;
}

void inspect(const StreamingConcatenationExpression &stream, const Type &target, const State &known,
             const Report &report, AdviceList &result) {
    if (!target.isSimpleBitVector())
        return;
    const VariableSymbol *first = nullptr;
    int32_t missing = 0;
    uint64_t nominal = 0, live = 0;
    SourceRange where;
    for (auto &part : stream.streams()) {
        auto var = variable(*part.operand);
        auto it = known.find(var);
        if (!var || it == known.end())
            return;
        const Type *object = &var->getType().getCanonicalType();
        ConstantRange range{0, 0};
        if (auto array = object->as_if<FixedSizeUnpackedArrayType>()) {
            object = &array->elementType;
            range = array->range;
            if (part.withExpr) {
                EvalContext context(*var);
                auto bounds = part.withExpr->evalSelector(context, false);
                if (!bounds || !range.containsPoint(bounds->left) ||
                    !range.containsPoint(bounds->right))
                    return;
                range = *bounds;
            }
        }
        if (!object->isClass() || !object->isFixedSize() || range.width() > 4096)
            return;
        auto width = object->getBitstreamWidth();
        if (!width)
            return;
        for (int64_t i = range.lower(); i <= range.upper(); ++i) {
            auto slot = it->second.present.find(int32_t(i));
            if (slot == it->second.present.end() && !it->second.inferDefault)
                return;
            nominal += width;
            if (slot != it->second.present.end() && slot->second)
                live += width;
            else if (!first) {
                first = var;
                missing = int32_t(i);
                where = part.operand->sourceRange;
            }
        }
    }
    // Packing only the live objects into an exactly sized result is intentional.
    if (!first || !live || nominal != target.getBitWidth())
        return;
    result.push_back(
        {"KL-TB-025",
         where.start(),
         report.local(
             "This stream skips a null class handle. The destination reserves a slot for every "
             "object. "
             "Initialize each slot or pack an explicit placeholder.",
             "ストリームでは null のクラスハンドルが飛ばされます。代入先は全要素分の幅です。"
             "各要素を生成するか、空きに対応する値を明示してください。"),
         {{"variable", first->name},
          {"missingIndex", missing},
          {"targetWidth", nominal},
          {"streamWidth", live}},
         {{first->location, report.local("handle declaration", "ハンドルの宣言")}},
         where.end()});
}
} // namespace

AdviceList inspectStreamSlots(const StatementList &list, const ProceduralBlockSymbol *process,
                              const Report &report) {
    State known;
    AdviceList result;
    bool initial = inferNull(process, list);
    for (auto stmt : list.list) {
        auto line = stmt->as_if<ExpressionStatement>();
        auto decl = stmt->as_if<VariableDeclStatement>();
        if (decl && !decl->symbol.getInitializer())
            continue;
        auto expr = line ? &line->expr : decl ? decl->symbol.getInitializer() : nullptr;
        if (!expr) {
            known.clear();
            initial = false;
            continue;
        }
        auto a = expr->as_if<AssignmentExpression>();
        if (a && a->isBlocking() && !a->timingControl && !a->isCompound()) {
            if (track(*a, known, initial))
                continue;
            auto rhs = &a->right().unwrapImplicitConversions();
            if (auto conversion = rhs->as_if<ConversionExpression>();
                conversion && conversion->conversionKind == ConversionKind::StreamingConcat)
                rhs = &conversion->operand();
            if (auto stream = rhs->as_if<StreamingConcatenationExpression>())
                inspect(*stream, *a->left().type, known, report, result);
        }
        Invalidate invalidate(known, initial);
        expr->visit(invalidate);
    }
    return result;
}
} // namespace kl
