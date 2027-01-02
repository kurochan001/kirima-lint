// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <set>
#include <sstream>

namespace kl {
namespace fs = std::filesystem;

bool Options::selects(std::string_view role) const {
    return profile == role || (profile == "mixed" && std::any_of(roleDirs.begin(), roleDirs.end(),
                                                                 [&](const auto &entry) {
                                                                     return entry.second == role;
                                                                 }));
}

void usage() {
    std::cout << R"(Usage: kirima-lint [options] source.sv ... | -f files.f
  --config FILE            Load version 1 project settings from TOML
  --profile rtl|tb|mixed   Select rule set (default rtl)
  --rtl-dir DIR            Apply RTL checks here in mixed mode (repeatable)
  --tb-dir DIR             Apply TB checks here in mixed mode (repeatable)
  --shared-dir DIR         Limit shared files to common checks in mixed mode
  --top NAME               Elaborate a top-level module
  --std VERSION            1800-2023 (default), 1800-2017 or 1364-2005
  -f FILE                  Read paths and compilation flags relative to FILE
  -I DIR  -D NAME[=VALUE]  Add an include directory or preprocessor definition
  -G NAME=VALUE            Override a top value parameter (once per name)
  --timescale UNIT/PREC    Default time scale, e.g. 1ns/1ps
  --external-dir DIR       Count external findings separately (repeatable)
  --single-unit            Parse all files as one compilation unit
  --check ID               Add an optional check (repeatable)
                           rtl: KL-RTL-004 through KL-RTL-071
                                KL-RTL-015 through KL-RTL-018 cover design quality
                                CDC: KL-RTL-017 (multi-bit), KL-RTL-019 (single-source
                                reconvergence), KL-RTL-020 (multi-source reconvergence)
                                KL-RTL-021 through KL-RTL-024 check synchronizer stages
                                KL-RTL-025 through KL-RTL-030 check updates and expressions
                                KL-RTL-031 and KL-RTL-032 check array order and carry loss
                                KL-RTL-033 through KL-RTL-038 review code coverage
                                KL-RTL-039 through KL-RTL-044 check slices, priority and AXI signals
                                KL-RTL-045 through KL-RTL-050 check masks, addresses and registers
                                KL-RTL-051 and KL-RTL-052 review loops and request handling
                                KL-RTL-053 and KL-RTL-054 check carry loss and high impedance
                                KL-RTL-055 and KL-RTL-057 check RISC-V timer and PLIC comparisons
                                KL-RTL-056 checks an always_comb pattern for kirimasim 0.7.5 VM
                                KL-RTL-058 through KL-RTL-062 check order numbers, partial loops,
                                function inputs, always @* at time 0 and PREADY during reset
                                KL-RTL-063 checks the alignment of narrow streams
                                KL-RTL-064 and KL-RTL-065 check waits and loop variables in always @*
                                KL-RTL-066 and KL-RTL-067 check stale reads and fill parameters
                                KL-RTL-068 targets Icarus Verilog 13.0
                                KL-RTL-069 targets Verilator 5.052 and 5.054
                                KL-RTL-070 finds comparisons decided by a widened ~
                                KL-RTL-071 finds constants that overflow 32 bits
                           tb: KL-TB-004 through KL-TB-055,
                               KL-UVM-001 through KL-UVM-030,
                               KL-RAND-003 through KL-RAND-010, KL-SVA-001 through KL-SVA-023,
                               KL-COV-001 through KL-COV-013, KL-AMS-001
                               KL-TB-019 and KL-TB-020 review test inputs and termination
                               KL-TB-021 through KL-TB-025 check races, file I/O, setup and streams
                               KL-TB-026 through KL-TB-028 check loops, disable fork and handles
                               KL-RAND-005 checks signed remainders of $random
                               KL-SVA-017 compares disable iff with the register reset
                               KL-COV-011 finds covergroups that are never sampled
                               KL-TB-029 checks unused CV-X-IF connections
                               KL-TB-030 checks test termination before assertion reporting
                               KL-SVA-018 checks one-cycle bus response properties
                               KL-TB-031 and KL-TB-032 check limits with X and fixed vector widths
                               KL-COV-012 finds covers that the initial reset already matches
                               KL-SVA-019 targets sequences on Verilator 5.052 and 5.054
                               KL-SVA-020 targets hierarchical names in checks on Yosys 0.70
                               KL-TB-033 through KL-TB-035 check static data and read order
                               KL-TB-036 and KL-TB-037 check rounded delays
                               KL-TB-038 through KL-TB-040 check wait fork, constructors, clocking
                               KL-RAND-006 finds hidden random variables
                               KL-SVA-021 finds sequences that stay pending
                               KL-TB-041 and KL-TB-042 check arguments of tasks that wait
                               KL-TB-043 through KL-TB-046 check sensitivity, disable, $feof, clocks
                               KL-TB-047 through KL-TB-049 check termination, lost events and drives
                               KL-TB-050 targets Icarus Verilog 13.0
                               KL-TB-051 targets Verilator 5.052 and 5.054
                               KL-TB-052 and KL-TB-053 check program exit and ignored casts
                               KL-RAND-007 through KL-RAND-010 check indexes, guards, weights, sizes
                               KL-COV-013 finds bins that other bins leave empty
                               KL-SVA-022 and KL-SVA-023 check pass actions and $assertoff
                               KL-UVM-022 through KL-UVM-024 review test exclusions, queues and arbitration
                               KL-TB-054 finds members selected from parenthesized expressions
                               KL-TB-055 finds X and Z that match any value in a set
                               KL-UVM-025 through KL-UVM-030 review library behavior found by
                               kirimasim-uvm-tests
                               KL-SVA-013 through KL-SVA-016 review sampling and assumptions
                               KL-COV-009 and KL-COV-010 review embedded covergroups
                               KL-AMS-001 checks names for kirimasim-ams bridges
                               KL-COV-007 and KL-COV-008 review coverage accounting
                               KL-TB-018 targets DPI-C array slices on kirimasim 0.7.4
                               KL-TB-014 through KL-TB-017 check time calculations and decisions
                               KL-UVM-010 through KL-UVM-012 review patterns and config fields
                               KL-UVM-013 through KL-UVM-015 review reporting and response settings
                               KL-UVM-016 through KL-UVM-021 review RAL and object state
                               KL-SVA-012 targets the formal fork with svlang 6c25f24
  --time-order FILE        Compare delay scales with the same files reordered
                           (implies --check KL-TB-008, tb only)
  --tidy NAME              Enable a slang-tidy check (repeatable)
  --synthesis portable     Check the portable RTL synthesis policy (opt in)
  --lang en|ja             Diagnostic language (default en)
  --format text|json|sarif|baseline   Report or baseline candidate on stdout
  --baseline FILE          Compare against reviewed baseline entries
  --waivers FILE           Apply reviewed waivers with UTC expiration dates
  --version  --help
Exit codes: 0 pass, 1 policy failure, 2 input/analysis failure, 3 tool failure.
)";
}

namespace {
using BadInput = std::invalid_argument;

// File lists are data. Do not run a shell, expand variables or accept tool options.
Strings tokenize(std::istream &in, const std::string &name) {
    Strings tokens;
    std::string line;
    size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        char quote = 0;
        std::string token;
        auto flush = [&] {
            if (!token.empty()) {
                tokens.push_back(token);
                token.clear();
            }
        };
        for (size_t i = 0; i < line.size(); ++i) {
            const char c = line[i];
            if (c == '\\' && i + 1 < line.size() &&
                (line[i + 1] == ' ' || line[i + 1] == '"' || line[i + 1] == '\\')) {
                token += line[++i];
            } else if (quote) {
                if (c == quote)
                    quote = 0;
                else
                    token += c;
            } else if (c == '"' || (c == '\'' && token.empty()))
                quote = c;
            else if (std::isspace(static_cast<unsigned char>(c)))
                flush();
            else if (token.empty() && (c == '#' || line.compare(i, 2, "//") == 0))
                break;
            else
                token += c;
        }
        if (quote)
            throw BadInput(name + ":" + std::to_string(lineNo) + ": unmatched quote");
        flush();
    }
    if (in.bad())
        throw BadInput("cannot read " + name);
    return tokens;
}

void arguments(Options &o, const Strings &args, const fs::path &base, std::set<fs::path> &active) {
    bool positional = false;
    auto path = [&](const std::string &raw) {
        if (raw.empty())
            throw BadInput("empty path");
        return (base / raw).lexically_normal().string();
    };
    for (size_t i = 0; i < args.size(); ++i) {
        const auto &arg = args[i];
        auto value = [&]() -> std::string {
            if (++i == args.size() || args[i].empty() || args[i].starts_with("--"))
                throw BadInput("missing value for " + arg);
            return args[i];
        };
        auto shortValue = [&] { return arg.size() == 2 ? value() : arg.substr(2); };
        if (positional)
            o.sources.push_back(path(arg));
        else if (arg == "--")
            positional = true;
        else if (arg == "-f") {
            auto list = path(value());
            std::error_code ec;
            auto key = fs::canonical(list, ec);
            if (ec || !fs::is_regular_file(key, ec))
                throw BadInput("cannot open " + list);
            if (active.size() >= 64 || !active.insert(key).second)
                throw BadInput("recursive or deeply nested file list: " + list);
            std::istringstream stream(readSetupFile(o, list));
            arguments(o, tokenize(stream, list), fs::path(list).parent_path(), active);
            active.erase(key);
        } else if (arg.starts_with("-I"))
            o.includes.push_back(path(shortValue()));
        else if (arg.starts_with("-D"))
            o.defines.push_back(shortValue());
        else if (arg.starts_with("-G"))
            o.parameters.push_back(shortValue());
        else if (arg.starts_with("+incdir+") || arg.starts_with("+define+")) {
            std::istringstream input(arg.substr(8));
            std::string part;
            if (arg.back() == '+')
                throw BadInput("empty argument in " + arg);
            while (std::getline(input, part, '+')) {
                if (part.empty())
                    throw BadInput("empty argument in " + arg);
                if (arg.starts_with("+incdir+"))
                    o.includes.push_back(path(part));
                else
                    o.defines.push_back(part);
            }
        } else if (arg == "--single-unit")
            o.singleUnit = true;
        else if (!arg.starts_with('-') && !arg.starts_with('+'))
            o.sources.push_back(path(arg));
        else if (!active.empty())
            throw BadInput("unsupported file-list option: " + arg);
        else if (arg == "--help" || arg == "-h")
            o.help = true;
        else if (arg == "--version")
            o.version = true;
        else if (arg == "--top")
            o.top = value();
        else if (arg == "--timescale")
            o.timescale = value();
        else if (arg.starts_with("--timescale=")) {
            o.timescale = arg.substr(12);
            if (o.timescale.empty())
                throw BadInput("missing value for --timescale");
        } else if (arg == "--external-dir" || arg == "--rtl-dir" || arg == "--tb-dir" ||
                   arg == "--shared-dir") {
            auto dir = path(value());
            std::error_code ec;
            auto canonical = fs::canonical(dir, ec);
            if (ec || !fs::is_directory(canonical, ec))
                throw BadInput((arg == "--external-dir" ? "cannot open external directory "
                                                        : "cannot open profile directory ") +
                               dir);
            auto requested = workspacePath(dir);
            if (requested.size() > 1 && requested.back() == '/')
                requested.pop_back();
            auto actual = workspacePath(canonical);
            if (requested != actual)
                o.directoryAliases.emplace(requested, actual);
            if (arg == "--external-dir") {
                o.externalDirs.push_back(canonical.generic_string());
                continue;
            }
            auto role = arg.substr(2, arg.size() - 6);
            auto [it, added] = o.roleDirs.emplace(canonical.generic_string(), role);
            if (!added && it->second != role)
                throw BadInput("conflicting profiles for " + dir);
        } else if (arg == "--time-order") {
            if (!o.timeOrder.empty())
                throw BadInput("duplicate --time-order");
            Options order;
            order.setupFiles = o.setupFiles;
            arguments(order, {"-f", value()}, base, active);
            o.setupFiles = std::move(order.setupFiles);
            if (order.sources.empty() || order.singleUnit || !order.includes.empty() ||
                !order.parameters.empty() || !order.defines.empty())
                throw BadInput("--time-order requires a nonempty paths-only file list");
            o.timeOrder = std::move(order.sources);
            o.optionalChecks.insert("KL-TB-008");
        } else if (arg == "--check")
            o.optionalChecks.insert(value());
        else if (arg == "--baseline" || arg == "--waivers") {
            auto &dest = arg == "--baseline" ? o.baseline : o.waivers;
            if (!dest.empty())
                throw BadInput("duplicate option: " + arg);
            dest = value();
        } else if (arg == "--tidy") {
            auto check = value();
            if (std::find(o.tidy.begin(), o.tidy.end(), check) == o.tidy.end())
                o.tidy.push_back(check);
        } else if (arg == "--synthesis") {
            auto policy = value();
            if (policy != "none" && policy != "portable")
                throw BadInput("unknown synthesis policy: " + policy);
            o.synthesis = policy;
        } else if (arg == "--std") {
            auto v = value();
            if (v != "1800-2023" && v != "1800-2017" && v != "1364-2005")
                throw BadInput("unknown language standard: " + v);
            o.standard = v;
        } else if (arg == "--profile") {
            auto v = value();
            if (v != "rtl" && v != "tb" && v != "mixed")
                throw BadInput("unknown profile: " + v);
            o.profile = v;
        } else if (arg == "--lang") {
            auto v = value();
            if (v != "en" && v != "ja")
                throw BadInput("unknown language: " + v);
            o.language = v;
        } else if (arg == "--format") {
            auto v = value();
            if (v != "text" && v != "json" && v != "sarif" && v != "baseline")
                throw BadInput("unknown format: " + v);
            o.format = v;
        } else
            throw BadInput("unknown option: " + arg);
    }
}
} // namespace

void parse(Options &o, const Strings &args) {
    // Even input errors preceding --format must produce a machine-readable report.
    for (size_t i = 0; i + 1 < args.size() && args[i] != "--"; ++i) {
        if (args[i] == "--format" &&
            (args[i + 1] == "json" || args[i + 1] == "sarif" || args[i + 1] == "baseline"))
            o.format = args[i + 1];
        if (args[i] == "--lang" && args[i + 1] == "ja")
            o.language = "ja";
    }
    std::set<fs::path> active;
    // Load project defaults once. Explicit CLI flags take precedence even if
    // placed before --config. Never interpret positional names as options.
    Strings command;
    bool positional = false;
    bool project = false;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--")
            positional = true;
        if (positional || args[i] != "--config") {
            command.push_back(args[i]);
            continue;
        }
        if (project || ++i == args.size() || args[i].empty() || args[i].starts_with("--"))
            throw BadInput("expected one --config FILE");
        project = true;
        fs::path config(args[i]);
        auto defaults = projectArguments(o, config);
        arguments(o, defaults, config.parent_path(), active);
    }
    arguments(o, command, {}, active);
    if (o.help || o.version)
        return;
    if (!o.roleDirs.empty() && o.profile != "mixed")
        throw BadInput("profile directories require --profile mixed");
    for (const auto &id : o.optionalChecks) {
        static const std::set<std::string> rtl = {
            "KL-RTL-004", "KL-RTL-005", "KL-RTL-006", "KL-RTL-007", "KL-RTL-008", "KL-RTL-009",
            "KL-RTL-010", "KL-RTL-011", "KL-RTL-012", "KL-RTL-013", "KL-RTL-014", "KL-RTL-015",
            "KL-RTL-016", "KL-RTL-017", "KL-RTL-018", "KL-RTL-019", "KL-RTL-020", "KL-RTL-021",
            "KL-RTL-022", "KL-RTL-023", "KL-RTL-024", "KL-RTL-025", "KL-RTL-026", "KL-RTL-027",
            "KL-RTL-028", "KL-RTL-029", "KL-RTL-030", "KL-RTL-031", "KL-RTL-032", "KL-RTL-033",
            "KL-RTL-034", "KL-RTL-035", "KL-RTL-036", "KL-RTL-037", "KL-RTL-038", "KL-RTL-039",
            "KL-RTL-040", "KL-RTL-041", "KL-RTL-042", "KL-RTL-043", "KL-RTL-044", "KL-RTL-045",
            "KL-RTL-046", "KL-RTL-047", "KL-RTL-048", "KL-RTL-049", "KL-RTL-050", "KL-RTL-051",
            "KL-RTL-052", "KL-RTL-053", "KL-RTL-054", "KL-RTL-055", "KL-RTL-056", "KL-RTL-057",
            "KL-RTL-058", "KL-RTL-059", "KL-RTL-060", "KL-RTL-061", "KL-RTL-062",
            "KL-RTL-063", "KL-RTL-064", "KL-RTL-065", "KL-RTL-066", "KL-RTL-067", "KL-RTL-068",
            "KL-RTL-069", "KL-RTL-070", "KL-RTL-071"};
        static const std::set<std::string> tb = {
            "KL-TB-004",  "KL-TB-005",  "KL-TB-006",  "KL-TB-007",   "KL-TB-008",   "KL-TB-009",
            "KL-UVM-001", "KL-UVM-002", "KL-UVM-003", "KL-SVA-001",  "KL-SVA-002",  "KL-COV-001",
            "KL-TB-010",  "KL-TB-011",  "KL-TB-012",  "KL-RAND-003", "KL-RAND-004", "KL-SVA-003",
            "KL-SVA-004", "KL-COV-002", "KL-COV-003", "KL-TB-013",   "KL-UVM-004",  "KL-UVM-005",
            "KL-UVM-006", "KL-UVM-007", "KL-UVM-008", "KL-UVM-009",  "KL-SVA-005",  "KL-SVA-006",
            "KL-SVA-007", "KL-SVA-008", "KL-SVA-009", "KL-SVA-010",  "KL-SVA-011",  "KL-SVA-012",
            "KL-COV-004", "KL-COV-005", "KL-COV-006", "KL-TB-014",   "KL-TB-015",   "KL-TB-016",
            "KL-TB-017",  "KL-TB-018",  "KL-COV-007", "KL-COV-008",  "KL-UVM-010",  "KL-UVM-011",
            "KL-UVM-012", "KL-UVM-013", "KL-UVM-014", "KL-UVM-015",  "KL-UVM-016",  "KL-UVM-017",
            "KL-UVM-018", "KL-UVM-019", "KL-UVM-020", "KL-UVM-021",  "KL-TB-019",   "KL-TB-020",
            "KL-SVA-013", "KL-SVA-014", "KL-SVA-015", "KL-SVA-016",  "KL-COV-009",  "KL-COV-010",
            "KL-AMS-001", "KL-TB-021",  "KL-TB-022",  "KL-TB-023",   "KL-TB-024",   "KL-TB-025",
            "KL-UVM-022", "KL-UVM-023", "KL-UVM-024", "KL-RAND-005", "KL-TB-026",   "KL-TB-027",
            "KL-TB-028",  "KL-SVA-017", "KL-COV-011", "KL-TB-029",   "KL-TB-030",   "KL-SVA-018",
            "KL-TB-031",  "KL-TB-032",  "KL-COV-012", "KL-SVA-019",  "KL-SVA-020",
            "KL-TB-033",  "KL-TB-034",  "KL-TB-035",  "KL-TB-036",   "KL-TB-037",   "KL-TB-038",
            "KL-TB-039",  "KL-TB-040",  "KL-RAND-006", "KL-SVA-021",
            "KL-TB-041",  "KL-TB-042",  "KL-TB-043",  "KL-TB-044",   "KL-TB-045",   "KL-TB-046",
            "KL-RAND-007", "KL-RAND-008", "KL-RAND-009", "KL-RAND-010", "KL-COV-013",
            "KL-SVA-022", "KL-SVA-023",
            "KL-TB-047",  "KL-TB-048",  "KL-TB-049",  "KL-TB-050",   "KL-TB-051",   "KL-TB-052",
            "KL-TB-053",  "KL-TB-054",  "KL-UVM-025", "KL-UVM-026", "KL-UVM-027",  "KL-UVM-028",
            "KL-UVM-029", "KL-UVM-030", "KL-TB-055"};
        if (!rtl.contains(id) && !tb.contains(id))
            throw BadInput("unknown optional check: " + id);
        std::string expected = rtl.contains(id) ? "rtl" : "tb";
        if (!o.selects(expected) || (id == "KL-TB-008" && o.profile == "mixed"))
            throw BadInput(id + " requires --profile " + expected +
                           (id == "KL-TB-008" ? "" : " or mixed with --" + expected + "-dir"));
    }
    if (o.enabled("KL-TB-008")) {
        auto sorted = [](Strings paths) {
            std::sort(paths.begin(), paths.end());
            return paths;
        };
        if (o.timeOrder == o.sources || sorted(o.timeOrder) != sorted(o.sources))
            throw BadInput(
                "KL-TB-008 requires --time-order with the same sources in another order");
    }
    if (o.synthesis != "none" && !o.selects("rtl"))
        throw BadInput("--synthesis portable requires --profile rtl or mixed with --rtl-dir");
    if (o.format == "baseline" && (!o.baseline.empty() || !o.waivers.empty()))
        throw BadInput("generate a baseline without --baseline or --waivers");
    if (o.sources.empty())
        throw BadInput("no source files");
    std::set<std::string_view> names;
    for (const auto &param : o.parameters) {
        auto pos = param.find('=');
        if (pos == std::string::npos || pos == 0 || pos + 1 == param.size())
            throw BadInput("expected NAME=VALUE for -G: " + param);
        if (!names.insert(std::string_view(param).substr(0, pos)).second)
            throw BadInput("duplicate parameter override: " + param.substr(0, pos));
    }
}
} // namespace kl
