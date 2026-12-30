// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "optional.h"
#include <algorithm>
#include <slang/ast/expressions/CallExpression.h>
#include <slang/syntax/AllSyntax.h>
#include <slang/syntax/SyntaxPrinter.h>
#include <slang/syntax/SyntaxTree.h>
#include <slang/util/String.h>

namespace kl {
using namespace slang;

namespace {
bool boundary(std::string_view bytes, size_t offset) {
    return offset <= bytes.size() &&
           (offset == bytes.size() || (static_cast<unsigned char>(bytes[offset]) & 0xc0) != 0x80);
}

// The buffer has already passed UTF-8 validation. Each leading byte starts
// one UTF-16 unit, or a surrogate pair for a four-byte sequence.
size_t utf16Column(std::string_view prefix) {
    size_t column = 1;
    for (unsigned char ch : prefix) {
        if ((ch & 0xc0) != 0x80)
            column += ch >= 0xf0 ? 2 : 1;
    }
    return column;
}

// Scope boundaries use physical offsets only for lookup. The policy key
// contains declaration names so moving a method does not rename its findings.
std::string_view ownerAt(const Context::File &file, size_t offset) {
    auto next = file.owners.upper_bound(offset);
    if (next == file.owners.begin())
        return {};
    return std::prev(next)->second;
}

void recordOwner(Context &ctx, const syntax::SyntaxNode &node) {
    std::string name;
    parsing::Token keyword, end;
    if (auto fn = node.as_if<syntax::FunctionDeclarationSyntax>()) {
        keyword = fn->prototype->keyword;
        end = fn->end;
        name = syntax::SyntaxPrinter().setIncludeTrivia(false).print(*fn->prototype->name).str();
    } else if (auto cls = node.as_if<syntax::ClassDeclarationSyntax>()) {
        keyword = cls->classKeyword;
        end = cls->endClass;
        name = cls->name.valueText();
    } else
        return;
    const auto first = keyword.location(), last = end.range().end();
    if (name.empty() || !first || !last || first.buffer() != last.buffer() ||
        first.offset() >= last.offset())
        return;
    auto it = ctx.files.find(first.buffer());
    if (it == ctx.files.end())
        return;
    auto &file = it->second;
    // Parents are visited first. Restore their name at the nested scope's end.
    auto parent = std::string(ownerAt(file, first.offset()));
    file.owners[first.offset()] = parent + Json::array({keyword.valueText(), name}).dump();
    file.owners[last.offset()] = std::move(parent);
}

std::string classify(const Options &opts, const std::filesystem::path &path) {
    size_t longest = 0;
    std::string role = "unclassified";
    for (const auto &[dir, label] : opts.roleDirs) {
        if (dir.size() <= longest)
            continue;
        auto rel = path.lexically_relative(dir);
        if (!rel.empty() && !rel.is_absolute() && *rel.begin() != "..") {
            longest = dir.size();
            role = label;
        }
    }
    return role;
}
} // namespace

bool Context::matchesRole(SourceLocation loc, std::string_view role) const {
    if (report.opts.profile != "mixed")
        return report.opts.profile == role;
    if (!loc || loc == SourceLocation::NoLocation)
        return false;
    auto it = files.find(sm.getFullyExpandedLoc(loc).buffer());
    if (it == files.end())
        return false;
    return report.inputRoles.at(it->second.path) == role;
}

bool Context::applies(SourceLocation loc, std::string_view rule) const {
    if (report.opts.profile != "mixed")
        return true;
    const bool rtl = rule.starts_with("KL-RTL-") || rule.starts_with("KL-SYNTH-");
    return matchesRole(loc, rtl ? "rtl" : "tb");
}

SourceRange invocationRange(const ast::CallExpression &call) {
    // Slang can expose only the callee name on the bound call.
    const syntax::SyntaxNode *node = call.syntax;
    // The constraint block can contain its own findings. Highlight just the call.
    if (node && node->kind == syntax::SyntaxKind::ArrayOrRandomizeMethodExpression)
        node = node->as<syntax::ArrayOrRandomizeMethodExpressionSyntax>().method;
    if (node && node->kind == syntax::SyntaxKind::InvocationExpression) {
        auto range = node->sourceRange();
        if (range.start() == call.sourceRange.start())
            return range;
    }
    return call.sourceRange;
}

SourceLocation Context::argumentSpelling(SourceLocation loc, std::string_view raw) const {
    // Only follow argument substitutions. A definition, stringification or
    // pasted token is not evidence for a highlight in the caller's source.
    auto source = loc;
    while (sm.isMacroArgLoc(source))
        source = sm.getOriginalLoc(source);
    if (source == loc || raw.empty())
        return loc;
    auto file = files.find(source.buffer());
    if (file == files.end())
        return loc;
    auto bytes = file->second.bytes;
    if (source.offset() > bytes.size() || bytes.substr(source.offset(), raw.size()) != raw)
        return loc;
    return source;
}

void Context::indexSource(const syntax::SyntaxTree &tree) {
    for (auto id : tree.getSourceBufferIds()) {
        const auto &path = sm.getFullPath(id);
        if (path.empty() || !path.is_absolute() || files.contains(id))
            continue;
        auto &file = files[id];
        file.path = workspacePath(path);
        file.bytes = sm.getSourceText(id);
        // slang owns this buffer and includes one trailing sentinel in the view.
        if (file.bytes.ends_with('\0'))
            file.bytes.remove_suffix(1);
        if (report.opts.format == "sarif")
            file.validUtf8 = isValidUTF8(file.bytes);
        if (!report.inputs.contains(file.path))
            report.inputs.emplace(file.path, sha256(file.bytes));
        file.lines.push_back(0);
        for (size_t i = 0; i < file.bytes.size(); ++i) {
            if (file.bytes[i] == '\r') {
                if (i + 1 < file.bytes.size() && file.bytes[i + 1] == '\n')
                    ++i;
            } else if (file.bytes[i] != '\n')
                continue;
            file.lines.push_back(i + 1);
        }
        for (const auto &dir : report.opts.externalDirs) {
            auto rel = path.lexically_relative(dir);
            if (!rel.empty() && !rel.is_absolute() && *rel.begin() != "..") {
                file.external = true;
                break;
            }
        }
        if (report.opts.profile == "mixed")
            report.inputRoles[file.path] = file.external ? "external" : classify(report.opts, path);
    }
    // Two include sites can select different headers for the same spelling.
    // Use the physical file at the expansion site as the search origin.
    for (const auto &directive : tree.getIncludeDirectives()) {
        if (!directive.buffer)
            continue;
        auto from = sm.getIncludedFrom(directive.buffer.id);
        if (!from || from == SourceLocation::NoLocation)
            continue;
        auto parent = files.find(sm.getFullyExpandedLoc(from).buffer());
        if (parent == files.end())
            continue;
        Json edge = {{"name", directive.path},
                     {"path", workspacePath(sm.getFullPath(directive.buffer.id))}};
        if (directive.isSystem)
            edge["system"] = true;
        report.includes[parent->second.path].insert(std::move(edge));
    }
    // Use actual parser tokens for declarations and point diagnostics. Never
    // guess token lengths from identifier spelling or expand a macro as source.
    bool policy = report.opts.format != "text" || !report.opts.baseline.empty() ||
                  !report.opts.waivers.empty();
    std::vector<const syntax::SyntaxNode *> pending{&tree.root()};
    while (!pending.empty()) {
        auto node = pending.back();
        pending.pop_back();
        if (policy)
            recordOwner(*this, *node);
        for (auto i = node->getChildCount(); i > 0; --i) {
            if (auto child = node->childNode(i - 1)) {
                pending.push_back(child);
                continue;
            }
            auto token = node->childToken(i - 1);
            if (!token || token.isMissing() || token.rawText().empty())
                continue;
            auto loc = token.location();
            auto file = files.find(loc.buffer());
            if (file == files.end()) {
                // Used by macroOrigin for navigation only. Keep the primary
                // finding at the expansion and never infer an editable range.
                auto original = argumentSpelling(loc, token.rawText());
                if (auto origin = files.find(original.buffer()); origin != files.end())
                    origin->second.tokens.emplace_back(original.offset(), token.rawText().size());
                continue;
            }
            auto length = token.rawText().size();
            // A vector literal consists of separate size, base and value
            // tokens. The first token alone does not identify the literal.
            if (auto literal = node->as_if<syntax::IntegerVectorExpressionSyntax>()) {
                auto range = literal->sourceRange();
                if (range.start() == loc) {
                    auto end = range.end();
                    length = end.buffer() == loc.buffer() && end.offset() > loc.offset() &&
                                     literal->base.location().buffer() == loc.buffer() &&
                                     !literal->value.isMissing()
                                 ? end.offset() - loc.offset()
                                 : 0;
                }
            }
            file->second.tokens.emplace_back(loc.offset(), length);
        }
    }
    for (auto id : tree.getSourceBufferIds()) {
        if (auto found = files.find(id); found != files.end())
            std::sort(found->second.tokens.begin(), found->second.tokens.end());
    }
}

Json Context::location(SourceLocation loc) const { return location(SourceRange(loc, {})); }

Json Context::location(SourceRange range) const {
    auto loc = range.start();
    if (!loc || loc == SourceLocation::NoLocation)
        return nullptr;
    const bool macro = sm.isMacroLoc(loc);
    loc = sm.getFullyExpandedLoc(loc);
    if (!loc || loc == SourceLocation::NoLocation)
        return nullptr;
    auto found = files.find(loc.buffer());
    if (found == files.end()) {
        auto line = sm.getLineNumber(loc), col = sm.getColumnNumber(loc);
        if (!line || !col)
            return nullptr;
        return {{"path", sm.getFileName(loc)},
                {"line", line},
                {"column", col},
                {"unmappedReason", "untracked"}};
    }
    const auto &file = found->second;
    auto coordinate = [&](size_t offset) {
        auto upper = std::upper_bound(file.lines.begin(), file.lines.end(), offset);
        return std::pair{static_cast<size_t>(upper - file.lines.begin()), offset - upper[-1] + 1};
    };
    const size_t start = loc.offset();
    auto [line, column] = coordinate(start);
    Json result = {{"path", file.path}, {"line", line}, {"column", column}};
    auto end = range.end();
    size_t stop = start;
    if (end && end.buffer() == loc.buffer())
        stop = end.offset();
    else if (!end) {
        auto token = std::lower_bound(file.tokens.begin(), file.tokens.end(), start,
                                      [](auto t, size_t pos) { return t.first < pos; });
        if (token != file.tokens.end() && token->first == start)
            stop = start + token->second;
    }
    if (macro || (end && sm.isMacroLoc(end)))
        result["unmappedReason"] = "macro";
    else if (stop <= start || !boundary(file.bytes, start) || !boundary(file.bytes, stop))
        result["unmappedReason"] = "no-range";
    else {
        auto [endLine, endColumn] = coordinate(stop);
        result["endLine"] = endLine;
        result["endColumn"] = endColumn;
        if (report.opts.format == "sarif" && file.validUtf8) {
            auto units = [&](size_t row, size_t offset) {
                auto begin = file.lines[row - 1];
                if (row == 1 && file.bytes.starts_with("\xef\xbb\xbf"))
                    begin += 3;
                return begin <= offset ? utf16Column(file.bytes.substr(begin, offset - begin)) : 0;
            };
            auto first = units(line, start), last = units(endLine, stop);
            if (first && last)
                report.regions.try_emplace(result, Json{{"startLine", line},
                                                        {"startColumn", first},
                                                        {"endLine", endLine},
                                                        {"endColumn", last}});
        }
    }
    if (file.external)
        report.externalLocations.insert(result);
    if (report.opts.format != "text" || !report.opts.baseline.empty() ||
        !report.opts.waivers.empty()) {
        auto extentEnd = end;
        if (macro || (end && sm.isMacroLoc(end))) {
            auto rangeEnd = end ? end : range.start();
            extentEnd = sm.getFullyExpandedRange(SourceRange(range.start(), rangeEnd)).end();
        }
        std::string_view extent;
        if (extentEnd && extentEnd.buffer() == loc.buffer() && extentEnd.offset() > start &&
            extentEnd.offset() <= file.bytes.size())
            extent = file.bytes.substr(start, extentEnd.offset() - start);
        rememberSource(report.anchors, result, sm.getSourceLine(loc), extent, ownerAt(file, start));
    }
    return result;
}
} // namespace kl
