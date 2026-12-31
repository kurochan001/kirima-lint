// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>

namespace kl {
namespace {
using namespace std::chrono;
using Key = std::pair<std::string, std::string>;
struct Entry {
    Json record;
    bool expired;
};
using Entries = std::map<Key, Entry>;

// Stable, non-cryptographic FNV-1a identifiers. Keep source lines out of the report.
std::string digest(std::string_view bytes) {
    uint64_t value = 14695981039346656037ULL;
    for (unsigned char c : bytes) {
        value ^= c;
        value *= 1099511628211ULL;
    }
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << value;
    return out.str();
}

std::string configId(const Report &r) {
    return digest(
        Json::array({ruleset, KL_SLANG_REVISION, r.opts.profile, r.configuration()}).dump());
}

std::string fingerprint(const Json &f, const Anchors &anchors, const std::string &config) {
    auto site = [&](Json loc) -> std::string {
        if (loc.is_null())
            return {};
        loc.erase("message");
        auto it = anchors.find(loc);
        return it == anchors.end() ? "" : it->second;
    };
    auto primary = site(f.at("location"));
    if (primary.empty())
        return {};
    auto evidence = f.at("evidence");
    // The outer declaration is already among the related positions. Do not key on line numbers.
    evidence.erase("outerDeclaration");
    if (f.at("ruleId") == "KL-RTL-001" || f.at("ruleId") == "KL-SVA-003")
        evidence.erase("example"); // Illustrative values do not identify the diagnostic.
    Json key = Json::array(
        {f.at("ruleId"), f.at("severity"), primary, evidence, f.value("instances", Json::array())});
    if (f.at("ruleId") == "slang/dynamic-cast-const") {
        // Fully resolved pairs are already in the key. Retain the raw
        // message set as a conservative fallback for any unmatched pair.
        if (!evidence.contains("classPairs")) {
            std::set<std::string> variants;
            for (const auto &d : f.at("originalDiagnostics"))
                variants.insert(d.at("message").get<std::string>());
            key.push_back(variants);
        }
    } else if (f.at("origin") != "kirima-lint")
        key.push_back(f.at("message"));
    for (const auto &loc : f.at("relatedLocations")) {
        auto anchor = site(loc);
        if (anchor.empty())
            return {};
        key.push_back(anchor);
    }
    return config + digest(key.dump());
}

bool expired(const std::string &s, sys_days today) {
    auto invalid = std::invalid_argument("invalid expires date (expected YYYY-MM-DD)");
    if (s.size() != 10 || s[4] != '-' || s[7] != '-')
        throw invalid;
    auto number = [&](size_t pos, size_t len) -> unsigned {
        unsigned value = 0;
        for (char c : std::string_view(s).substr(pos, len)) {
            if (c < '0' || c > '9')
                throw invalid;
            value = value * 10 + unsigned(c - '0');
        }
        return value;
    };
    year_month_day date{year(int(number(0, 4))), month(number(5, 2)), day(number(8, 2))};
    if (!date.ok() || int(date.year()) == 0)
        throw invalid;
    return sys_days(date) < today;
}

Json parseDocument(const std::string &input) {
    // A repeated key must not silently override a reviewed value.
    std::vector<std::set<std::string>> objects;
    return Json::parse(input, [&](int depth, Json::parse_event_t event, Json &item) {
        if (depth > 4)
            throw std::invalid_argument("unexpected nesting");
        if (event == Json::parse_event_t::object_start)
            objects.emplace_back();
        else if (event == Json::parse_event_t::object_end)
            objects.pop_back();
        else if (event == Json::parse_event_t::key &&
                 !objects.back().insert(item.get<std::string>()).second)
            throw std::invalid_argument("duplicate JSON key");
        return true;
    });
}

void readEntries(Entries &entries, Json &files, const std::string &file, bool waivers,
                 sys_days today) {
    if (file.empty())
        return;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        throw std::invalid_argument("cannot open " + file);
    std::ifstream input(file, std::ios::binary);
    if (!input)
        throw std::invalid_argument("cannot read " + file);
    try {
        std::ostringstream raw;
        raw << input.rdbuf();
        if (!raw || input.bad())
            throw std::invalid_argument("cannot read file");
        auto bytes = std::move(raw).str();
        auto doc = parseDocument(bytes);
        files[waivers ? "waivers" : "baseline"] = {{"path", workspacePath(file)},
                                                   {"sha256", sha256(bytes)}};
        auto schema = waivers ? "kirima-lint.waivers/1" : "kirima-lint.baseline/1";
        if (!doc.is_object() || doc.size() != 2 || doc.at("schema") != schema ||
            !doc.at("entries").is_array())
            throw std::invalid_argument("unexpected schema or fields");
        for (const auto &record : doc.at("entries")) {
            if (!record.is_object() || record.size() != (waivers ? 5u : 2u))
                throw std::invalid_argument("unexpected entry fields");
            auto field = [&](const char *key) {
                auto s = record.at(key).get<std::string>();
                if (s.find_first_not_of(" \r\n\t") == std::string::npos)
                    throw std::invalid_argument(std::string("empty ") + key);
                return s;
            };
            Key key(field("ruleId"), field("fingerprint"));
            if (key.second.size() != 32 ||
                key.second.find_first_not_of("0123456789abcdef") != std::string::npos)
                throw std::invalid_argument("invalid fingerprint");
            bool stale = false;
            if (waivers) {
                field("reviewer");
                field("reason");
                stale = expired(field("expires"), today);
            }
            if (!entries.try_emplace(key, Entry{record, stale}).second)
                throw std::invalid_argument("duplicate or overlapping entry");
        }
    } catch (const Json::exception &) {
        throw std::invalid_argument(file + ": malformed JSON or missing or invalid fields");
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument(file + ": " + e.what());
    }
}
} // namespace

void rememberSource(Anchors &anchors, const Json &loc, std::string_view line,
                    std::string_view extent, std::string_view owner) {
    auto begin = line.find_first_not_of(" \t");
    if (begin == std::string_view::npos)
        return;
    auto column = loc.at("column").get<size_t>();
    if (column <= begin)
        return;
    auto trimmed = line.substr(begin, line.find_last_not_of(" \t") - begin + 1);
    auto key = Json::array({loc.at("path"), column - begin, digest(trimmed)});
    if (!owner.empty())
        key.push_back(Json::array({"owner", owner}));
    // A changed continuation or macro argument invalidates the previous review.
    if (extent.find_first_of("\r\n") != std::string_view::npos)
        key.push_back(digest(extent));
    auto anchor = digest(key.dump());
    auto [it, inserted] = anchors.try_emplace(loc, anchor);
    if (!inserted && it->second != anchor)
        it->second.clear();
}

void Report::applyPolicy() {
    Entries entries;
    const auto today = floor<days>(system_clock::now());
    try {
        readEntries(entries, policyFiles, opts.baseline, false, today);
        readEntries(entries, policyFiles, opts.waivers, true, today);
    } catch (const std::invalid_argument &e) {
        fail(2, "KL-POLICY", local("Invalid policy: ", "指摘管理ファイルのエラー: ") + e.what());
        return;
    }

    auto config = configId(*this);
    std::map<Key, std::vector<size_t>> matches;
    for (size_t i = 0; i < findings.size(); ++i) {
        auto &f = findings[i];
        if (f.at("severity") == "error")
            continue;
        auto id = fingerprint(f, anchors, config);
        if (!id.empty()) {
            f["fingerprint"] = id;
            matches[{f.at("ruleId").get<std::string>(), id}].push_back(i);
        }
    }
    auto note = [&](const Key &key, std::string_view kind, const std::string &message) {
        policyNotes.push_back({{"ruleId", key.first},
                               {"fingerprint", key.second},
                               {"kind", kind},
                               {"message", message}});
    };
    for (const auto &[key, positions] : matches) {
        if (positions.size() > 1) {
            note(key, "ambiguous",
                 local("Ambiguous match. Review all occurrences.",
                       "照合先が複数あります。各指摘を確認してください。"));
            continue;
        }
        if (opts.format == "baseline")
            candidate.push_back({{"ruleId", key.first}, {"fingerprint", key.second}});
    }

    for (const auto &[key, entry] : entries) {
        const bool waiver = entry.record.contains("expires");
        auto it = matches.find(key);
        if (entry.expired)
            note(key, "expired", local("Expired waiver.", "除外の期限が切れています。"));
        if (it == matches.end()) {
            if (waiver)
                note(key, "unused", local("Unused waiver.", "未使用の除外です。"));
            else
                note(key, "unmatched",
                     local("Unmatched baseline entry.", "一致しない既知の指摘です。"));
            continue;
        }
        if (entry.expired || it->second.size() != 1)
            continue;
        auto &f = findings[it->second.front()];
        f["status"] = waiver ? "waived" : "known-debt";
        if (waiver)
            f["waiver"] = entry.record;
    }
}
} // namespace kl
