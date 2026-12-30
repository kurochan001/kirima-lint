// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace kl {
using Json = nlohmann::json;
using Strings = std::vector<std::string>;

struct Options {
    std::string profile = "rtl";
    std::string language = "en";
    std::string format = "text";
    std::string standard = "1800-2023";
    std::string synthesis = "none";
    std::string top;
    Strings sources, includes, defines, parameters, tidy;
    bool singleUnit = false;
    bool help = false;
    bool version = false;
};

void parse(Options &options, const Strings &args);
void usage();

struct Report {
    explicit Report(const Options &options) : opts(options) {}
    const Options &opts;
    Json findings = Json::array();
    Json checks = {{"compilation", "skipped"}, {"analysis", "skipped"}, {"rules", "skipped"}};
    int failure = 0;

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
