// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <algorithm>
#include <iostream>
#include <tuple>

namespace kl {
Json &Report::add(std::string id, std::string message, Json location, std::string severity,
                  std::string origin) {
    findings.push_back({{"ruleId", std::move(id)},
                        {"origin", std::move(origin)},
                        {"severity", std::move(severity)},
                        {"confidence", "high"},
                        {"message", std::move(message)},
                        {"location", std::move(location)},
                        {"relatedLocations", Json::array()},
                        {"evidence", Json::object()},
                        {"status", "new"}});
    return findings.back();
}

void Report::fail(int code, std::string id, std::string message) {
    failure = std::max(failure, code);
    add(std::move(id), std::move(message), nullptr, "error");
}

namespace {
void printLocation(const Json &loc) {
    if (!loc.is_null())
        std::cout << loc.at("path").get_ref<const std::string &>() << ':' << loc.at("line") << ':'
                  << loc.at("column") << ": ";
}
auto sortKey(const Json &finding) {
    const auto &loc = finding.at("location");
    return std::tuple(loc.is_null() ? "" : loc.at("path").get<std::string>(),
                      loc.is_null() ? 0 : loc.at("line").get<size_t>(),
                      loc.is_null() ? 0 : loc.at("column").get<size_t>(),
                      finding.at("ruleId").get<std::string>(),
                      finding.at("evidence").value("outcome", ""));
}
} // namespace

Json Report::configuration() const {
    Json config = {{"sources", opts.sources},
                   {"timeOrder", opts.timeOrder},
                   {"timescale", opts.timescale},
                   {"externalDirs", opts.externalDirs},
                   {"top", opts.top},
                   {"synthesis", opts.synthesis},
                   {"standard", opts.standard},
                   {"defines", opts.defines},
                   {"includeDirs", opts.includes},
                   {"parameters", opts.parameters},
                   {"singleUnit", opts.singleUnit},
                   {"optionalChecks", opts.optionalChecks},
                   {"tidy", opts.tidy}};
    for (auto field : {"sources", "includeDirs", "externalDirs", "timeOrder"})
        for (auto &path : config[field])
            path = workspacePath(path.get<std::string>());
    if (!opts.directoryAliases.empty())
        config["directoryAliases"] = opts.directoryAliases;
    if (!sourceAliases.empty())
        config["sourceAliases"] = sourceAliases;
    for (const auto &[dir, role] : opts.roleDirs)
        config["roleDirs"][workspacePath(dir)] = role;
    return config;
}

int Report::output() {
    std::stable_sort(findings.begin(), findings.end(),
                     [](const auto &a, const auto &b) { return sortKey(a) < sortKey(b); });
    int exitCode = failure;
    size_t externalCount = 0;
    for (auto &f : findings) {
        bool external = externalLocations.contains(f.at("location"));
        f["scope"] = external ? "external" : "project";
        if (opts.profile == "mixed" && !f["location"].is_null()) {
            auto it = inputRoles.find(f["location"]["path"].get<std::string>());
            if (it != inputRoles.end())
                f["role"] = it->second;
        }
        externalCount += external;
        if (failure || external || f["status"] != "new")
            f.erase("remedies");
        if (f.at("status") == "new" && f.at("severity") != "advice")
            exitCode = std::max(exitCode, 1);
    }
    const bool complete = exitCode < 2;
    if (opts.format == "baseline" && complete) {
        Json doc = {{"schema", "kirima-lint.baseline/1"}, {"entries", std::move(candidate)}};
        std::cout << doc.dump(2) << '\n';
    } else if (opts.format != "text") {
        Json result = {
            {"schema", "kirima-lint.report/1"},
            {"tool",
             {{"version", KL_VERSION}, {"slangRevision", KL_SLANG_REVISION}, {"ruleset", ruleset}}},
            {"profile", opts.profile},
            {"counts", {{"project", findings.size() - externalCount}, {"external", externalCount}}},
            {"configuration", configuration()},
            {"policyNotes", std::move(policyNotes)},
            {"complete", complete},
            {"clean", complete && findings.empty()},
            {"gate", !complete       ? "incomplete"
                     : exitCode == 0 ? "pass"
                                     : "fail"},
            {"exitCode", exitCode},
            {"checks", checks},
            {"findings", std::move(findings)}};
        // The applied policy affects an editor run, but must never affect the
        // fingerprint that the same policy is trying to match.
        if (!policyFiles.empty())
            result["configuration"]["policyFiles"] = policyFiles;
        result["inputs"] = Json::array();
        for (const auto &[path, hash] : inputs) {
            Json input = {{"path", path}, {"sha256", hash}};
            if (auto it = inputRoles.find(path); it != inputRoles.end())
                input["role"] = it->second;
            if (auto it = includes.find(path); it != includes.end())
                input["includes"] = it->second;
            result["inputs"].push_back(std::move(input));
        }
        for (const auto &[path, hash] : opts.setupFiles)
            result["setupFiles"].push_back({{"path", path}, {"sha256", hash}});
        if (complete) {
            Json identity = {{"tool", result["tool"]},
                             {"configuration", result["configuration"]},
                             {"profile", opts.profile}};
            result["configSha256"] = sha256(identity.dump());
        }
        if (!timing.is_null())
            result["timingComparison"] = timing;
        if (opts.format == "sarif")
            result = sarif(result);
        std::cout << result.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
    } else {
        for (const auto &f : findings) {
            if (f.at("scope") == "external")
                std::cout << local("[external] ", "[外部] ");
            printLocation(f.at("location"));
            std::cout << f.at("severity").get<std::string>() << " ["
                      << f.at("ruleId").get<std::string>() << "] ";
            if (f.at("status") != "new")
                std::cout << '(' << f.at("status").get<std::string>() << ") ";
            std::cout << f.at("message").get<std::string>() << '\n';
            for (const auto &r : f.at("relatedLocations")) {
                std::cout << "  ";
                printLocation(r);
                std::cout << r.value("message", local("related location", "関連位置")) << '\n';
            }
        }
        for (const auto &note : policyNotes)
            std::cout << note.at("message").get<std::string>() << " ["
                      << note.at("ruleId").get<std::string>() << "] "
                      << note.at("fingerprint").get<std::string>() << '\n';
        for (const auto &[path, role] : inputRoles) {
            if (role == "unclassified")
                std::cout << local("Unclassified (common checks only): ",
                                   "未分類（共通検査のみ）　")
                          << path << '\n';
        }
        if (!opts.externalDirs.empty())
            std::cout << local("Project findings: ", "プロジェクトの指摘　")
                      << findings.size() - externalCount << local(", external: ", "　外部の指摘　")
                      << externalCount << '\n';
        if (!timing.is_null())
            std::cout << local("Matched delay sites: ", "照合した遅延の数　")
                      << timing.at("matchedSites") << " / " << timing.at("primarySites") << '\n';
        if (!complete)
            std::cout << local("Analysis incomplete.", "解析未完了です。") << '\n';
        else if (findings.empty())
            std::cout << local("No findings.", "指摘なし。") << '\n';
    }
    return exitCode;
}
} // namespace kl
