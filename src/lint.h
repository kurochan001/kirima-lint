// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace kl {
using Json = nlohmann::json;
using Strings = std::vector<std::string>;

std::string sha256(std::string_view bytes);
std::string workspacePath(const std::filesystem::path &input);
struct Options {
    std::string profile = "rtl";
    std::string language = "en";
    std::string format = "text";
    std::string standard = "1800-2023";
    std::string synthesis = "none";
    std::string top, baseline, waivers, timescale;
    Strings sources, includes, defines, parameters, tidy, timeOrder, externalDirs;
    std::set<std::string, std::less<>> optionalChecks;
    // Physical source directories for mixed analysis, canonicalized at parse time.
    std::map<std::string, std::string> roleDirs;
    std::map<std::string, std::string> directoryAliases;
    std::map<std::string, std::string> setupFiles;
    bool selects(std::string_view role) const;
    bool enabled(std::string_view id) const { return optionalChecks.contains(id); }
    bool singleUnit = false;
    bool help = false;
    bool version = false;
};

std::string readSetupFile(Options &opts, const std::filesystem::path &path);
Strings projectArguments(Options &opts, const std::filesystem::path &path);
void parse(Options &options, const Strings &args);
void usage();

inline constexpr const char *ruleset = "1";
using Anchors = std::map<Json, std::string>;
void rememberSource(Anchors &anchors, const Json &loc, std::string_view line,
                    std::string_view extent, std::string_view owner);

struct TimeObservation {
    std::string scale;
    Json module, directive;
    bool ambiguous = false;
};

struct Report {
    explicit Report(const Options &options) : opts(options) {}
    const Options &opts;
    Json findings = Json::array();
    Json checks = {{"compilation", "skipped"}, {"analysis", "skipped"}, {"rules", "skipped"}};
    int failure = 0;
    Anchors anchors;
    std::map<Json, Json> regions;
    Json sarif(const Json &report) const;
    std::map<std::string, std::string> sourceAliases;
    std::map<std::string, std::string> inputs;
    std::map<std::string, std::set<Json>> includes;
    std::map<std::string, std::string> inputRoles;
    std::set<Json> externalLocations;
    std::map<Json, TimeObservation> delays;
    Json timing;
    Json policyFiles = Json::object();
    Json policyNotes = Json::array();
    Json candidate = Json::array();
    Json configuration() const;
    void applyPolicy();

    std::string local(std::string_view en, std::string_view ja) const {
        return std::string(opts.language == "ja" ? ja : en);
    }
    Json &add(std::string id, std::string message, Json location = nullptr,
              std::string severity = "warning", std::string origin = "kirima-lint");
    void fail(int code, std::string id, std::string message);
    int output();
};

void analyze(Report &report);
} // namespace kl
