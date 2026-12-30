// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"

namespace kl {
namespace {
// OASIS SARIF 2.1.0 sections 3.4 and 3.11. Do not synthesize absolute paths
// or turn source fragments in diagnostics into placeholders or embedded links.
std::string uri(std::string_view path) {
    if (path.empty() || path.starts_with('/') || path.starts_with("../") ||
        path.find_first_of("\\:") != std::string_view::npos)
        return {};
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (unsigned char c : path) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '/' || c == '-' || c == '.' || c == '_' || c == '~')
            result += c;
        else {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}

Json message(const Json &value) {
    std::string text;
    for (char c : value.get_ref<const std::string &>()) {
        if (c == '{' || c == '}')
            text += c;
        else if (c == '[' || c == ']' || c == '\\')
            text += '\\';
        text += c;
    }
    return {{"text", text}};
}

void copyFields(Json &dest, const Json &source, std::initializer_list<const char *> fields) {
    for (auto key : fields)
        if (source.contains(key))
            dest[key] = source.at(key);
}
} // namespace

Json Report::sarif(const Json &report) const {
    auto physical = [&](Json location) -> Json {
        if (location.is_null())
            return nullptr;
        location.erase("message");
        auto match = regions.find(location);
        if (match == regions.end())
            return nullptr;
        auto path = uri(location.at("path").get_ref<const std::string &>());
        if (path.empty())
            return nullptr;
        return {{"physicalLocation",
                 {{"artifactLocation", {{"uri", path}, {"uriBaseId", "%SRCROOT%"}}},
                  {"region", match->second}}}};
    };

    Json properties;
    copyFields(properties, report,
               {"profile", "complete", "clean", "gate", "counts", "checks", "configSha256",
                "policyNotes", "timingComparison"});
    Json invocation = {{"executionSuccessful", report.at("complete")},
                       {"exitCode", report.at("exitCode")}};
    Json driver = {{"name", "kirima-lint"},
                   {"version", KL_VERSION},
                   {"properties", {{"slangRevision", KL_SLANG_REVISION}, {"ruleset", ruleset}}},
                   {"rules", Json::array()}};
    std::map<std::string, size_t> indices;
    Json results = Json::array();
    for (const auto &finding : report.at("findings")) {
        auto id = finding.at("ruleId").get<std::string>();
        auto [it, added] = indices.try_emplace(id, indices.size());
        if (added)
            driver["rules"].push_back({{"id", id}});
        auto text = message(finding.at("message"));
        Json result = {
            {"ruleId", id},
            {"ruleIndex", it->second},
            {"message", text},
            {"level", finding.at("severity") == "advice" ? Json("note") : finding.at("severity")}};
        auto &props = result["properties"];
        copyFields(props, finding,
                   {"origin", "scope", "role", "confidence", "status", "evidence", "instances"});
        auto where = physical(finding.at("location"));
        if (!where.is_null())
            result["locations"] = Json::array({where});
        else {
            const auto &loc = finding.at("location");
            props["unmappedReason"] =
                loc.is_null() ? "no-location" : loc.value("unmappedReason", "unavailable");
        }
        for (const auto &related : finding.at("relatedLocations")) {
            auto target = physical(related);
            if (target.is_null())
                continue;
            auto &links = result["relatedLocations"];
            target["id"] = links.size() + 1;
            if (related.contains("message"))
                target["message"] = message(related.at("message"));
            links.push_back(std::move(target));
        }
        if (finding.contains("fingerprint"))
            result["partialFingerprints"]["kirimaLint/v1"] = finding.at("fingerprint");
        if (finding.at("status") == "waived") {
            const auto &waiver = finding.at("waiver");
            result["suppressions"] = Json::array({{{"kind", "external"},
                                                   {"status", "accepted"},
                                                   {"justification", waiver.at("reason")}}});
            props["expires"] = waiver.at("expires");
        } else if (!opts.baseline.empty())
            result["baselineState"] = finding.at("status") == "known-debt" ? "unchanged" : "new";
        if (!report.at("complete").get<bool>() && finding.at("severity") == "error") {
            Json notification = {{"level", "error"}, {"message", text}};
            if (result.contains("locations"))
                notification["locations"] = result.at("locations");
            invocation["toolExecutionNotifications"].push_back(std::move(notification));
        }
        results.push_back(std::move(result));
    }

    Json run = {{"tool", {{"driver", std::move(driver)}}},
                {"columnKind", "utf16CodeUnits"},
                {"invocations", Json::array({std::move(invocation)})},
                {"properties", std::move(properties)},
                {"results", std::move(results)}};
    return {{"$schema",
             "https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/schemas/sarif-schema-2.1.0.json"},
            {"version", "2.1.0"},
            {"runs", Json::array({std::move(run)})}};
}
} // namespace kl
