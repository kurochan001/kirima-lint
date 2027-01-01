// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "semantics.h"
#include <set>
#include <slang/ast/ASTVisitor.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
const ClassType *parentClass(const ClassType &type) {
    auto base = type.getBaseClass();
    return base ? base->getCanonicalType().as_if<ClassType>() : nullptr;
}

const ClassPropertySymbol *ownProperty(const Expression &expr, const ClassType &type) {
    auto &value = expr.unwrapImplicitConversions();
    if (auto element = value.as_if<ElementSelectExpression>())
        return ownProperty(element->value(), type);
    if (auto range = value.as_if<RangeSelectExpression>())
        return ownProperty(range->value(), type);
    const Symbol *symbol = nullptr;
    if (value.kind == ExpressionKind::NamedValue)
        symbol = value.getSymbolReference();
    else if (auto member = value.as_if<MemberAccessExpression>()) {
        if (!member->value().isThisHandle())
            return ownProperty(member->value(), type);
        symbol = &member->member;
    }
    auto property = symbol ? symbol->as_if<ClassPropertySymbol>() : nullptr;
    return property && property->getParentScope() == &type &&
                   property->lifetime != VariableLifetime::Static
               ? property
               : nullptr;
}

// Virtual methods that a constructor calls on the object under construction.
struct VirtualCalls : ASTVisitor<VirtualCalls, VisitFlags::AllGood> {
    std::map<std::string_view, const CallExpression *> calls;
    void handle(const CallExpression &call) {
        visitDefault(call);
        if (call.isSystemCall() || (call.thisClass() && !call.thisClass()->isThisHandle()))
            return;
        auto method = std::get<const SubroutineSymbol *>(call.subroutine);
        // super.method() selects the base version, so no override runs.
        const bool super =
            call.syntax && call.syntax->getFirstToken().kind == parsing::TokenKind::SuperKeyword;
        if (method->isVirtual() && !super)
            calls.try_emplace(method->name, &call);
    }
};

// The first write to each property of the derived class.
struct Writes : ASTVisitor<Writes, VisitFlags::AllGood> {
    const ClassType &type;
    std::vector<std::pair<const ClassPropertySymbol *, SourceRange>> writes;
    std::set<const ClassPropertySymbol *> seen;
    explicit Writes(const ClassType &type) : type(type) {}
    void write(const Expression &target) {
        auto property = ownProperty(target, type);
        if (property && seen.insert(property).second)
            writes.emplace_back(property, target.sourceRange);
    }
    void handle(const AssignmentExpression &expr) {
        write(expr.left());
        visitDefault(expr);
    }
    void handle(const CallExpression &call) {
        auto name = call.getSubroutineName();
        if (call.isSystemCall() && (name == "push_back" || name == "push_front") &&
            !call.arguments().empty())
            write(*call.arguments()[0]);
        visitDefault(call);
    }
};

// IEEE 1800-2023 8.7. The properties of a class get their explicit default or
// uninitialized value after super.new returns. A value that an override stored
// while the base constructor ran is lost.
void inspectBaseCalls(const ClassType &type, const Report &report, AdviceList &result) {
    // A constructor of this class can store the value again after super.new.
    Writes restored(type);
    VirtualCalls repeated;
    if (auto own = type.getConstructor(); own && own->getParentScope() == &type) {
        own->getBody().visit(restored);
        own->getBody().visit(repeated);
    }
    for (auto base = parentClass(type); base; base = parentClass(*base)) {
        auto constructor = base->getConstructor();
        if (!constructor || constructor->getParentScope() != base)
            continue;
        VirtualCalls virtuals;
        constructor->getBody().visit(virtuals);
        for (auto &member : type.members()) {
            // An extern method is a prototype here. Its body is outside the class.
            auto prototype = member.as_if<MethodPrototypeSymbol>();
            auto found = prototype ? prototype->getSubroutine() : member.as_if<SubroutineSymbol>();
            auto it = found ? virtuals.calls.find(found->name) : virtuals.calls.end();
            if (it == virtuals.calls.end() || found->flags.has(MethodFlags::Static) ||
                member.getParentScope() != &type)
                continue;
            auto &method = *found;
            if (repeated.calls.contains(method.name))
                continue;
            Writes writes(type);
            method.getBody().visit(writes);
            for (auto &[property, range] : writes.writes) {
                if (restored.seen.contains(property))
                    continue;
                result.push_back(
                    {"KL-TB-039",
                     range.start(),
                     report.local("The base constructor calls this method before the properties of "
                                  "this class are initialized, so the value written here is lost.",
                                  "このメソッドは基底クラスのコンストラクタから、"
                                  "このクラスのプロパティの初期化より前に呼ばれます。"
                                  "ここで書いた値は初期化で失われます。"),
                     {{"property", property->name},
                      {"method", method.name},
                      {"base", base->name},
                      {"initializer", property->getInitializer() != nullptr}},
                     {{it->second->sourceRange.start(),
                       report.local("call from the base constructor",
                                    "基底クラスのコンストラクタからの呼び出し")},
                      {property->location,
                       report.local("property initialized later", "後で初期化されるプロパティ")}},
                     range.end()});
            }
        }
    }
}

// IEEE 1800-2023 8.14 and 18.5.2. A property of the same name hides the inherited
// one. Constraints of the base class keep acting on the hidden variable.
void inspectHiddenRandom(const ClassType &type, const Report &report, AdviceList &result) {
    struct Uses : ASTVisitor<Uses, VisitFlags::AllGood> {
        const Symbol *target;
        bool found = false;
        explicit Uses(const Symbol *target) : target(target) {}
        void handle(const NamedValueExpression &expr) { found |= &expr.symbol == target; }
        void handle(const MemberAccessExpression &expr) {
            found |= &expr.member == target;
            visitDefault(expr);
        }
    };
    for (auto &property : type.membersOfType<ClassPropertySymbol>()) {
        if (property.getParentScope() != &type || property.randMode == RandMode::None)
            continue;
        for (auto base = parentClass(type); base; base = parentClass(*base)) {
            const ClassPropertySymbol *hidden = nullptr;
            for (auto &other : base->membersOfType<ClassPropertySymbol>())
                if (other.name == property.name && other.getParentScope() == base)
                    hidden = &other;
            if (!hidden)
                continue;
            if (hidden->randMode == RandMode::None || hidden->visibility == Visibility::Local)
                break;
            // A constraint of this class that names both variables ties them on purpose.
            std::set<std::string_view> replaced;
            bool linked = false;
            for (auto &block : type.membersOfType<ConstraintBlockSymbol>()) {
                Uses uses(hidden);
                if (block.getParentScope() == &type)
                    block.getConstraints().visit(uses);
                linked |= uses.found;
                replaced.insert(block.name);
            }
            if (linked)
                break;
            const ConstraintBlockSymbol *rule = nullptr;
            for (auto owner = parentClass(type); owner && !rule; owner = parentClass(*owner)) {
                for (auto &block : owner->membersOfType<ConstraintBlockSymbol>()) {
                    // A derived constraint of the same name replaces this one.
                    if (!replaced.insert(block.name).second)
                        continue;
                    Uses uses(hidden);
                    block.getConstraints().visit(uses);
                    if (uses.found && !rule)
                        rule = &block;
                }
                if (owner == base)
                    break;
            }
            if (rule)
                result.push_back(
                    {"KL-RAND-006",
                     property.location,
                     report.local("This random variable hides an inherited one. The base "
                                  "constraint still applies only to the hidden variable.",
                                  "継承した乱数変数を同じ名前で隠しています。基底クラスの制約は"
                                  "隠れた変数だけに適用されます。"),
                     {{"variable", property.name},
                      {"base", base->name},
                      {"constraint", rule->name}},
                     {{hidden->location, report.local("hidden variable", "隠れた変数")},
                      {rule->location, report.local("base constraint", "基底クラスの制約")}},
                     property.location + property.name.size()});
            break;
        }
    }
}
} // namespace

AdviceList inspectClassMembers(const ClassType &type, const Report &report) {
    AdviceList result;
    if (report.opts.enabled("KL-TB-039"))
        inspectBaseCalls(type, report, result);
    if (report.opts.enabled("KL-RAND-006"))
        inspectHiddenRandom(type, report, result);
    return result;
}
} // namespace kl
