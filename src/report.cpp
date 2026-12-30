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
                      finding.at("ruleId").get<std::string>());
}
} // namespace

int Report::output() {
    std::stable_sort(findings.begin(), findings.end(),
                     [](const auto &a, const auto &b) { return sortKey(a) < sortKey(b); });
    int exitCode = failure;
    for (const auto &f : findings) {
        if (f.at("status") == "new" && f.at("severity") != "advice")
            exitCode = std::max(exitCode, 1);
    }
    const bool complete = exitCode < 2;
    if (opts.format == "json") {
        Json config = {{"sources", opts.sources},
                       {"top", opts.top},
                       {"synthesis", opts.synthesis},
                       {"standard", opts.standard},
                       {"defines", opts.defines},
                       {"includeDirs", opts.includes},
                       {"parameters", opts.parameters},
                       {"singleUnit", opts.singleUnit},
                       {"tidy", opts.tidy}};
        Json result = {
            {"schema", "kirima-lint.report/1"},
            {"tool",
             {{"version", KL_VERSION}, {"slangRevision", KL_SLANG_REVISION}, {"ruleset", "1"}}},
            {"profile", opts.profile},
            {"configuration", std::move(config)},
            {"complete", complete},
            {"clean", complete && findings.empty()},
            {"gate", exitCode == 0 ? "pass" : "fail"},
            {"exitCode", exitCode},
            {"checks", checks},
            {"findings", std::move(findings)}};
        std::cout << result.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
    } else {
        for (const auto &f : findings) {
            printLocation(f.at("location"));
            std::cout << f.at("severity").get<std::string>() << " ["
                      << f.at("ruleId").get<std::string>() << "] "
                      << f.at("message").get<std::string>() << '\n';
            for (const auto &r : f.at("relatedLocations")) {
                std::cout << "  ";
                printLocation(r);
                std::cout << r.value("message", local("related location", "関連位置")) << '\n';
            }
        }
        if (!complete)
            std::cout << local("Analysis incomplete.", "解析未完了です。") << '\n';
        else if (findings.empty())
            std::cout << local("No findings.", "指摘なし。") << '\n';
    }
    return exitCode;
}
} // namespace kl
