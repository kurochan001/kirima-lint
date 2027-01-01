// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "suite_checks.h"
#include <slang/ast/ASTVisitor.h>
#include <slang/syntax/AllSyntax.h>

namespace kl {
using namespace slang;
using namespace slang::ast;
namespace {
// Only the forms that were measured are listed. The programs, the expected
// results and the results of each release are in docs/EVALUATION.
struct ToolForms {
    const Report &report;
    AdviceList &result;
    std::string id;
    std::string_view tool;
    std::string_view versions;

    void add(SourceRange range, std::string_view form, std::string english, std::string japanese,
             std::vector<std::pair<SourceLocation, std::string>> related = {}) {
        result.push_back({id,
                          range.start(),
                          report.local(std::move(english), std::move(japanese)),
                          {{"form", form}, {"tool", tool}, {"versions", versions}},
                          std::move(related),
                          range.end()});
    }
};

template <typename T> struct DesignVisitor : ASTVisitor<T, VisitFlags::AllGood> {
    void handle(const InstanceBodySymbol &body) {
        if (!body.isUninstantiated())
            this->visitDefault(body);
    }
    void handle(const GenerateBlockSymbol &block) {
        if (!block.isUninstantiated)
            this->visitDefault(block);
    }
    void handle(const PackageSymbol &package) {
        if (package.name != "uvm_pkg")
            this->visitDefault(package);
    }
};

struct IcarusRtl : DesignVisitor<IcarusRtl> {
    using DesignVisitor::handle;
    ToolForms &forms;
    explicit IcarusRtl(ToolForms &forms) : forms(forms) {}

    // a[i] >>>= n, a[i] /= n and a[i] %= n lose the sign of the element. The same
    // holds for a member of a packed structure and for a property of a class.
    void handle(const AssignmentExpression &expr) {
        if (expr.isCompound() &&
            (*expr.op == BinaryOperator::ArithmeticShiftRight ||
             *expr.op == BinaryOperator::Divide || *expr.op == BinaryOperator::Mod) &&
            expr.left().type->isSigned() && expr.left().type->isIntegral()) {
            auto element = expr.left().as_if<ElementSelectExpression>();
            auto member = expr.left().as_if<MemberAccessExpression>();
            const bool array = element && element->value().type->isUnpackedArray();
            const bool field =
                member && (member->value().type->isIntegral() || member->value().type->isClass());
            if (array || field)
                forms.add(expr.sourceRange, "signedElementUpdate",
                          "Icarus Verilog treats this element as unsigned here, so a negative value "
                          "gives a wrong result. Write a = a op b instead.",
                          "Icarus Verilog はここで要素を符号なしとして計算し、負の値の結果を"
                          "誤ります。a = a op b の形で書いてください。");
        }
        visitDefault(expr);
    }

    // typedef int row_t[4]; row_t t[2]; swaps the two dimensions.
    void handle(const VariableSymbol &var) {
        auto &type = var.getType();
        auto element = type.getArrayElementType();
        if (type.hasFixedRange() && type.isUnpackedArray() && element && element->isAlias() &&
            element->isUnpackedArray() && element->hasFixedRange() &&
            !(type.getFixedRange() == element->getFixedRange()))
            forms.add({var.location, var.location + var.name.size()}, "typedefDimensions",
                      "Icarus Verilog swaps the dimensions of an array whose element type is a "
                      "typedef of an array. Write all dimensions in the declaration.",
                      "Icarus Verilog は、配列の typedef を要素とする配列で次元を入れ替えます。"
                      "宣言にすべての次元を直接書いてください。",
                      {{element->location, forms.report.local("array typedef", "配列の typedef")}});
        visitDefault(var);
    }
};

// Methods that a derived class overrides, and handles that can refer to an
// object of a derived class. Specializations repeat a declaration, so compare
// its location.
struct Overridden : DesignVisitor<Overridden> {
    using DesignVisitor::handle;
    std::map<SourceLocation, SourceLocation> methods;
    std::set<SourceLocation> constructed;
    std::set<SourceLocation> shared;
    // A handle that only ever gets its own new object has the type of the object.
    bool exact(const Expression &object) const {
        auto symbol = object.unwrapImplicitConversions().getSymbolReference();
        return symbol && constructed.contains(symbol->location) &&
               !shared.contains(symbol->location);
    }
    void store(const Symbol *target, const Expression &value) {
        if (!target)
            return;
        auto &source = value.unwrapImplicitConversions();
        // A conversion marks an object of a derived class.
        if (&source == &value && source.kind == ExpressionKind::NewClass)
            constructed.insert(target->location);
        else if (source.kind != ExpressionKind::NullLiteral)
            shared.insert(target->location);
    }
    void handle(const AssignmentExpression &expr) {
        store(expr.left().getSymbolReference(), expr.right());
        visitDefault(expr);
    }
    void handle(const VariableSymbol &var) {
        if (auto init = var.getInitializer())
            store(&var, *init);
        visitDefault(var);
    }
    void handle(const ClassPropertySymbol &var) {
        if (auto init = var.getInitializer())
            store(&var, *init);
        visitDefault(var);
    }
    void handle(const SubroutineSymbol &method) {
        for (auto base = method.getOverride(); base; base = base->getOverride())
            methods.try_emplace(base->location, method.location);
        visitDefault(method);
    }
};

struct ForkStatements : ASTVisitor<ForkStatements, VisitFlags::AllGood> {
    bool found = false;
    void handle(const BlockStatement &block) {
        found |= block.blockKind != StatementBlockKind::Sequential;
        visitDefault(block);
    }
};

const CallExpression *queueSize(const Expression &expr) {
    auto call = expr.unwrapImplicitConversions().as_if<CallExpression>();
    return call && call->isSystemCall() && call->getSubroutineName() == "size" &&
                   !call->arguments().empty() && call->arguments()[0]->type->isQueue()
               ? call
               : nullptr;
}

struct IcarusTb : DesignVisitor<IcarusTb> {
    using DesignVisitor::handle;
    ToolForms &forms;
    const Overridden &overridden;
    const SubroutineSymbol *task = nullptr;
    IcarusTb(ToolForms &forms, const Overridden &overridden)
        : forms(forms), overridden(overridden) {}

    void handle(const SubroutineSymbol &method) {
        ForkStatements forks;
        method.getBody().visit(forks);
        auto saved = task;
        task = method.subroutineKind == SubroutineKind::Task && !forks.found ? &method : nullptr;
        visitDefault(method);
        task = saved;
    }

    void handle(const DisableForkStatement &stmt) {
        if (task)
            forms.add(stmt.sourceRange, "disableForkInTask",
                      "In Icarus Verilog, disable fork in a task does not end the processes that "
                      "the caller started. Move it to the caller.",
                      "Icarus Verilog では、タスク内の disable fork は呼び出し元が起動した"
                      "処理を終了させません。呼び出し元に移してください。",
                      {{task->location, forms.report.local("task", "タスク")}});
    }

    void handle(const CallExpression &call) {
        if (!call.isSystemCall()) {
            auto method = std::get<const SubroutineSymbol *>(call.subroutine);
            // Icarus Verilog reports an error for a pure virtual method.
            auto it = method->isVirtual() && !method->flags.has(MethodFlags::Pure)
                          ? overridden.methods.find(method->location)
                          : overridden.methods.end();
            const bool super = call.syntax && call.syntax->getFirstToken().kind ==
                                                  parsing::TokenKind::SuperKeyword;
            const bool exact = call.thisClass() && overridden.exact(*call.thisClass());
            if (it != overridden.methods.end() && !super && !exact)
                forms.add(invocationRange(call), "virtualCall",
                          "Icarus Verilog calls the method of the handle type here, not the "
                          "override of the object. Use another simulator for this test.",
                          "Icarus Verilog はここでハンドルの型のメソッドを呼び、オブジェクト側の"
                          "オーバーライドを呼びません。別のシミュレーターで実行してください。",
                          {{method->location, forms.report.local("called method", "呼ばれる側")},
                           {it->second, forms.report.local("override", "オーバーライド")}});
        }
        visitDefault(call);
    }

    void handle(const RangeSelectExpression &expr) {
        if (expr.value().type->isQueue())
            forms.add(expr.sourceRange, "queueSlice",
                      "Icarus Verilog ignores the bounds of this queue slice and gives the whole "
                      "queue. Copy the elements in a loop.",
                      "Icarus Verilog はキューの範囲選択の境界を無視し、キュー全体を返します。"
                      "ループで要素をコピーしてください。");
        visitDefault(expr);
    }

    void handle(const WaitStatement &stmt) {
        auto test = stmt.cond.unwrapImplicitConversions().as_if<BinaryExpression>();
        if (test) {
            using enum BinaryOperator;
            const bool left = queueSize(test->left()), right = queueSize(test->right());
            // Only a push can end a wait for size() != 0, and a push wakes it.
            auto limit = (left ? test->right() : test->left())
                             .unwrapImplicitConversions()
                             .as_if<IntegerLiteral>();
            const bool zero = limit && !limit->getValue().getActiveBits();
            const bool drains = (test->op == Equality && zero) ||
                                (test->op == Inequality && limit && !zero) ||
                                (left && (test->op == LessThan || test->op == LessThanEqual)) ||
                                (right && (test->op == GreaterThan || test->op == GreaterThanEqual));
            if (left != right && drains)
                forms.add(test->sourceRange, "queueSizeWait",
                          "In Icarus Verilog, pop_front and pop_back do not wake a wait on the "
                          "queue size. Trigger an event after the pop and wait for it.",
                          "Icarus Verilog では、pop_front や pop_back で要素数が変わっても、"
                          "この wait は再評価されません。取り出した後にイベントで知らせてください。");
        }
        visitDefault(stmt);
    }

    void handle(const BinaryExpression &expr) {
        using enum BinaryOperator;
        auto literal = [](const Expression &side) {
            return side.unwrapImplicitConversions().kind == ExpressionKind::StringLiteral;
        };
        const bool less = (expr.op == LessThan || expr.op == LessThanEqual) &&
                          expr.left().type->isString() && !literal(expr.left()) &&
                          literal(expr.right());
        const bool more = (expr.op == GreaterThan || expr.op == GreaterThanEqual) &&
                          expr.right().type->isString() && !literal(expr.right()) &&
                          literal(expr.left());
        if (less || more)
            forms.add(expr.sourceRange, "stringLiteralOrder",
                      "Icarus Verilog gives 1 for this comparison with a string literal whatever "
                      "the order is. Compare with a string variable.",
                      "Icarus Verilog は、文字列リテラルとのこの大小比較で、順序に関係なく 1 を"
                      "返します。リテラルを string 変数に入れて比べてください。");
        visitDefault(expr);
    }
};

struct VerilatorForms : DesignVisitor<VerilatorForms> {
    using DesignVisitor::handle;
    ToolForms &forms;
    const bool testbench;
    std::vector<const ProceduralBlockSymbol *> finals;
    const CallExpression *fatal = nullptr;
    VerilatorForms(ToolForms &forms, bool testbench) : forms(forms), testbench(testbench) {}

    void handle(const ConversionExpression &expr) {
        auto literal = expr.operand().as_if<IntegerLiteral>();
        const bool decimal = literal && literal->isDeclaredUnsized && literal->syntax &&
                             literal->syntax->kind == syntax::SyntaxKind::IntegerLiteralExpression;
        // slang gives such a literal 33 bits or more. A 32-bit context keeps the value.
        if (decimal && literal->getValue().getActiveBits() > 31 &&
            (expr.type->isFloating() || expr.type->getBitWidth() > literal->type->getBitWidth()))
            forms.add(literal->sourceRange, "largeDecimal",
                      "Verilator reads an unsized decimal above 2147483647 as a negative 32-bit "
                      "value and extends its sign here. Write the size, such as 64'd.",
                      "Verilator は、2147483647 を超えるサイズなしの 10 進数を 32 ビットの"
                      "負の値として符号拡張します。64'd のようにサイズを書いてください。");
        visitDefault(expr);
    }

    void handle(const AssignmentExpression &expr) {
        auto stream = expr.left().as_if<StreamingConcatenationExpression>();
        if (stream && stream->isFixedSize() && stream->getSliceSize() &&
            stream->getBitstreamWidth() % stream->getSliceSize())
            forms.add(stream->sourceRange, "partialSliceUnpack",
                      "Verilator orders the slices of this unpack differently from the standard, "
                      "because the width is not a multiple of the slice size. Pad the stream.",
                      "幅がスライスの倍数ではないため、Verilator はこの展開のスライスを規格と"
                      "異なる順に並べます。倍数の幅にそろえてください。");
        visitDefault(expr);
    }

    void handle(const CallExpression &call) {
        auto name = call.getSubroutineName();
        if (call.isSystemCall() && name == "$fatal" && !fatal)
            fatal = &call;
        if (testbench && !call.isSystemCall() && name == "stop" && call.thisClass() &&
            call.thisClass()->type->getCanonicalType().kind == SymbolKind::CovergroupType)
            forms.add(invocationRange(call), "covergroupStop",
                      "Verilator keeps sampling after stop(). Guard the sample() calls instead.",
                      "Verilator は stop() の後もサンプリングを続けます。sample() の呼び出しを"
                      "条件で止めてください。");
        visitDefault(call);
    }

    void handle(const ProceduralBlockSymbol &block) {
        if (block.procedureKind == ProceduralBlockKind::Final)
            finals.push_back(&block);
        visitDefault(block);
    }

    void finish() {
        if (!testbench || !fatal)
            return;
        for (auto block : finals)
            forms.add({block->location, block->location + 5}, "finalAfterFatal",
                      "Verilator does not run final procedures when $fatal ends the simulation. "
                      "Print the summary before $fatal.",
                      "Verilator は、$fatal で終了すると final を実行しません。"
                      "まとめの表示などは $fatal の前に行ってください。",
                      {{fatal->sourceRange.start(), forms.report.local("$fatal", "$fatal の呼び出し")}});
    }
};
} // namespace

AdviceList inspectIcarusRtl(const RootSymbol &root, const Report &report) {
    AdviceList result;
    ToolForms forms{report, result, "KL-RTL-068", "Icarus Verilog", "13.0"};
    IcarusRtl visitor(forms);
    root.visit(visitor);
    return result;
}

AdviceList inspectIcarusTb(const RootSymbol &root, const Report &report) {
    // Icarus Verilog 13.0 cannot compile UVM, so nobody runs such sources there.
    if (root.getCompilation().getPackage("uvm_pkg"))
        return {};
    AdviceList result;
    ToolForms forms{report, result, "KL-TB-050", "Icarus Verilog", "13.0"};
    Overridden overridden;
    root.visit(overridden);
    IcarusTb visitor(forms, overridden);
    root.visit(visitor);
    return result;
}

AdviceList inspectVerilatorForms(const RootSymbol &root, const Report &report) {
    AdviceList result;
    ToolForms forms{report, result, "", "Verilator", "5.052, 5.054"};
    for (auto id : {"KL-RTL-069", "KL-TB-051"}) {
        if (!report.opts.enabled(id))
            continue;
        forms.id = id;
        VerilatorForms visitor(forms, forms.id == "KL-TB-051");
        root.visit(visitor);
        visitor.finish();
    }
    return result;
}
} // namespace kl
