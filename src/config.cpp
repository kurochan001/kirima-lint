// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <array>
#include <fstream>
#include <stdexcept>
#include <toml++/toml.hpp>

namespace kl {
std::string readSetupFile(Options &opts, const std::filesystem::path &path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
        throw std::invalid_argument("cannot open " + path.string());
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw std::invalid_argument("cannot read " + path.string());
    std::string bytes;
    std::array<char, 8192> buffer;
    while (stream) {
        stream.read(buffer.data(), buffer.size());
        bytes.append(buffer.data(), static_cast<size_t>(stream.gcount()));
    }
    if (stream.bad() || !stream.eof())
        throw std::invalid_argument("cannot read " + path.string());
    if (bytes.find('\0') != std::string::npos)
        throw std::invalid_argument("NUL in " + path.string());
    auto digest = sha256(bytes);
    auto [it, added] = opts.setupFiles.try_emplace(workspacePath(path), digest);
    if (!added && it->second != digest)
        throw std::invalid_argument("input changed while reading " + path.string());
    return bytes;
}

// Convert only supported settings to existing parser operations. The final
// positional marker keeps source names such as "--help" strictly as data.
Strings projectArguments(Options &opts, const std::filesystem::path &path) {
    auto bad = [&](const std::string &reason) {
        return std::invalid_argument(path.string() + ": " + reason);
    };
    toml::table data;
    try {
        data = toml::parse(readSetupFile(opts, path));
    } catch (const toml::parse_error &e) {
        throw bad("TOML line " + std::to_string(e.source().begin.line) + ": " +
                  std::string(e.description()));
    }
    if (data["version"].value_exact<int64_t>() != 1)
        throw bad("expected version = 1");
    data.erase("version");
    auto string = [&](std::string_view key, const toml::node &node) {
        auto value = node.value_exact<std::string>();
        if (!value || value->empty() || value->find('\0') != std::string::npos)
            throw bad("expected a nonempty string for " + std::string(key));
        return *value;
    };
    Strings args;
    for (const auto &[key, flag] : {std::pair{"profile", "--profile"},
                                    {"standard", "--std"},
                                    {"top", "--top"},
                                    {"timescale", "--timescale"},
                                    {"synthesis", "--synthesis"},
                                    {"timeOrder", "--time-order"}}) {
        if (auto node = data.get(key)) {
            args.emplace_back(flag);
            args.push_back(string(key, *node));
            data.erase(key);
        }
    }
    if (auto node = data.get("singleUnit")) {
        auto enabled = node->value_exact<bool>();
        if (!enabled)
            throw bad("expected true or false for singleUnit");
        if (*enabled)
            args.emplace_back("--single-unit");
        data.erase("singleUnit");
    }

    for (const auto &[key, flag] : {std::pair{"includeDirs", "-I"},
                                    {"defines", "-D"},
                                    {"parameters", "-G"},
                                    {"rtlDirs", "--rtl-dir"},
                                    {"tbDirs", "--tb-dir"},
                                    {"sharedDirs", "--shared-dir"},
                                    {"externalDirs", "--external-dir"},
                                    {"optionalChecks", "--check"},
                                    {"tidy", "--tidy"},
                                    {"fileLists", "-f"},
                                    {"sources", "--"}}) {
        auto node = data.get(key);
        if (!node)
            continue;
        auto array = node->as_array();
        if (!array)
            throw bad(std::string("expected an array for ") + key);
        const bool positional = std::string_view(flag) == "--";
        if (positional)
            args.emplace_back("--");
        for (const auto &elem : *array) {
            if (!positional)
                args.emplace_back(flag);
            args.push_back(string(key, elem));
        }
        data.erase(key);
    }
    if (!data.empty())
        throw bad("unsupported setting: " + std::string(data.begin()->first.str()));
    return args;
}
} // namespace kl
