# kirima-lint

We use AI to assist development. People decide specifications and acceptance. [AI policy](AI_POLICY.md)

[日本語](README.ja.md)

[Build and run](#build-and-run) · [Rule reference](docs/rules/README.md) · [Illustrated guide (Japanese)](docs/rules/guide/README.md) · [Configuration](docs/CONFIG.md) · [Development plan](docs/PLAN.md) · [VS Code integration plan](docs/PLAN.md#vscode-plan)

[![CI](https://github.com/kurochan001/kirima-lint/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/kurochan001/kirima-lint/actions/workflows/ci.yml?query=branch%3Amain)
[![AI policy](https://github.com/kurochan001/kirima-lint/actions/workflows/ai-policy.yml/badge.svg?branch=main)](https://github.com/kurochan001/kirima-lint/actions/workflows/ai-policy.yml?query=branch%3Amain)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#build-and-run)
[![Linux](https://img.shields.io/badge/OS-Linux-FCC624?logo=linux&logoColor=black)](#build-and-run)
[![macOS](https://img.shields.io/badge/OS-macOS-000000?logo=apple&logoColor=white)](#build-and-run)
[![Apache-2.0 WITH LLVM-exception](https://img.shields.io/badge/license-Apache--2.0%20WITH%20LLVM--exception-blue)](LICENSE)

### Use of commercial simulators and other commercial EDA tools

Commercial software licenses may restrict reverse engineering, use of a product to develop competing products, and publication of comparisons and evaluation results.

To avoid license violations, keep development independent and make verification reproducible, this project prohibits the following activities regardless of the license terms of any individual product.

- Running commercial simulators or other commercial electronic design automation (EDA) tools for the purpose of development, investigation, comparison, or verification within this project
- Comparing behavior, performance or results with those of these products
- Reverse engineering these products or investigating how they work internally
- Asking a third party to perform any of the above activities
- Using or posting output or diagnostics from these products

This prohibition also covers third-party results, anonymized excerpts and summaries. Sharing this material through file attachments or external links is also prohibited.

Base implementation and verification on published standards and specifications, minimal examples you create to reproduce the behavior, analytical solutions, independent reference models and [open-source tools approved by the project](docs/OPEN_SOURCE_TOOLS.md).

## Project overview

kirima-lint checks Verilog and SystemVerilog RTL and SystemVerilog testbenches. It flags code that can compile yet lose signedness or let a mismatch slip through a test.

**Build `0.1.0-dev` from source.** There is no binary release yet. [Implementation status](docs/PLAN.md#prototype-status) · [Project evaluations](docs/EVALUATION.md)

![Sources and settings feed slang and kirima-lint. Consolidated findings and policy decisions are available as text, JSON or SARIF.](docs/images/analysis.svg)

## Build and run

Use CMake 3.28 or later, a C++20 compiler, Python 3.12 or later and Git. SHA-256 uses CommonCrypto on macOS and OpenSSL development files (`libssl-dev` on Ubuntu) elsewhere. The first configure step downloads a pinned slang revision and dependencies.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
build/kirima-lint --profile rtl tests/cases/shift.sv
build/kirima-lint --profile tb --lang ja --format json tests/cases/compare.sv
```

The last two commands each emit a warning and exit with `1`. A pass returns `0`, incomplete input or analysis returns `2`, and a tool failure returns `3`. Run `build/kirima-lint --help` for all options.

### Choosing a profile

| What to check | Options | Examples in this repository |
|---|---|---|
| Design RTL | `--profile rtl` (default) | [Right shift of a part-select](tests/editor/rtl/shift.sv) |
| Testbench | `--profile tb` | [X/Z comparisons](tests/editor/tb/check.sv) and [randomization constraints](tests/editor/random/stimulus.sv) |
| RTL and testbench in one elaboration | `--profile mixed` with directory options | [Mixed configuration](tests/editor/lint.toml) |

Paths in a file list passed with `-f` are relative to the containing list. Lists support `-I`, `-D`, `-G`, `+incdir+`, `+define+`, `--single-unit` and nested `-f` options. Each file is a separate compilation unit unless you use `--single-unit`.

Classify RTL and testbench inputs in the same elaboration with directory options. This example emits two warnings.

```sh
build/kirima-lint --profile mixed --rtl-dir tests/editor/rtl --tb-dir tests/editor/tb \
  --format json tests/editor/rtl/shift.sv tests/editor/tb/check.sv
```

In `mixed` mode, unclassified files receive only common checks. Inspect `inputs[].role` in JSON. See [configuration and precedence](docs/CONFIG.md) for nested directories and external libraries.

Use `--timescale 1ns/1ps` to supply a default time unit and precision. With `--external-dir vendor`, JSON distinguishes external findings in `scope` and `counts`. External warnings and errors still affect the gate.

### Choosing among 206 rules

| Profile | Default | Individually selectable | Synthesis policy | Total |
|---|---:|---:|---:|---:|
| Design (`rtl`) | 3 | 68 | 3 | 74 |
| Verification (`tb`) | 5 | 127 | 0 | 132 |
| Both profiles | 8 | 195 | 3 | **206** |

Look up a [rule ID](docs/rules/README.md#rule-index) or choose one of the [38 sample configurations](docs/CONFIG.md#check-sets). In `mixed` mode, assign roles by directory. The file-order comparison for `KL-TB-008` requires `tb`.

These counts cover kirima-lint rules. They exclude common slang diagnostics and slang-tidy checks.

### Enabling more checks

Add any of these options to the default checks. Repeat `--check` and `--tidy` to select multiple checks.

| Goal | Example | Applies to |
|---|---|---|
| Find delays, dynamic allocation and file operations | `--synthesis portable` | RTL |
| Find reads before assignment in `always_comb` | `--check KL-RTL-005` | RTL |
| Check for discarded `uvm_config_db::get` results | `--check KL-UVM-001` | Testbench |
| Check `$past` history and crosses driven by random values | `--check KL-SVA-001 --check KL-COV-001` | Testbench |
| Find `casex` | `--tidy NoCaseX` | Builds with slang-tidy |

The [rule index](docs/rules/README.md#rule-index) lists all 206 rules and how to enable them. Advice alone passes. Original slang and slang-tidy messages remain in English. Configure with `-DKL_WITH_TIDY=OFF` to omit slang-tidy.

Try the [four RTL design quality checks](docs/rules/README.md#rtl-quality) together with the [sample configuration](examples/rtl-quality.toml) and [example design](examples/rtl-quality.sv). Expect one advisory each for clock generation, reset polarity, bus transfer across clocks and input port order. The command exits with 0.

```sh
build/kirima-lint --config examples/rtl-quality.toml examples/rtl-quality.sv
```

To review [clock domain crossings (CDC)](docs/rules/README.md#cdc), use the [CDC configuration](examples/cdc.toml) with the [example design](examples/cdc.sv). Expect one advisory each for multi-bit CDC (`017`), single-source reconvergence (`019`) and multi-source reconvergence (`020`). The two configurations share `017`.

```sh
build/kirima-lint --config examples/cdc.toml examples/cdc.sv
```

Text output draws the paths using the design's signal names. In this `KL-RTL-019` example, two independent two-stage synchronizers sample `req`. Their outputs meet at an XOR (`^`).

```text
posedge src_clk         posedge dst_clk
[FF req] ---------+---> [FF a1] -> [FF a2] --+
                  |                          +-> [^]
                  +---> [FF b1] -> [FF b2] --+
```

You can select any check in these two groups individually. For example, `--check KL-RTL-021` adds only the first-stage fanout check.

| Checks | Run the example | Expected result |
|---|---|---|
| [CDC synchronizer stages](docs/rules/README.md#cdc-stages) (`021`–`024`) | `build/kirima-lint --config examples/cdc-stages.toml examples/cdc-stages.sv` | Four advisories with diagrams, exit 0 |
| [RTL updates and conditions](docs/rules/README.md#rtl-behavior) (`025`–`030`) | `build/kirima-lint --config examples/rtl-behavior.toml examples/rtl-behavior.sv` | Five advisories and one existing conversion warning, exit 1 |

### Checks from kirimasim-tests

Eleven [opt-in rules](docs/rules/README.md#suite-pitfalls) draw on SystemVerilog conformance tests and past test fixes. For example, `$onehot(grant)` passes when `grant` is `4'b01x0`. Use `--profile tb --check KL-SVA-003` to find assertions that may need a separate X/Z check.

| Configuration | What to review |
|---|---|
| [Two RTL checks](examples/rtl-pitfalls.toml) | Reversed unpacked array indices and carry loss in `{a + b}` |
| [Nine testbench checks](examples/tb-pitfalls.toml) | Process initialization, associative keys, array sums, constraints, assertion conditions and actions, transition bins and toggle measurement |

Use `--config examples/tb-pitfalls.toml` or `--config examples/rtl-pitfalls.toml` with your own source files. Both configurations leave the default rules enabled. To select individual checks, repeat `--check` with the appropriate profile.

### Checks from kirimasim-uvm-tests

Use the [seven optional checks](docs/rules/README.md#uvm-contracts) to find calls such as `start_item(null)` or a `default_sequence` wrapper registered for an item. The [sample configuration](examples/uvm-contracts.toml) expects your file list to include the UVM library and its compile options.

```sh
build/kirima-lint --config examples/uvm-contracts.toml -f tb.f
```

For one rule, use an option such as `--profile tb --check KL-UVM-006`. The [standalone example](docs/rules/guide/KL-UVM-006.md) needs no library download. See the [evaluation with two UVM libraries](docs/EVALUATION.md#uvm-contracts).

### Eight SVA checks from kirimasim-formal-tests

Use the [seven general checks](docs/rules/README.md#sva-formal) to review assumptions that exclude a trigger or cover, incompatible constraints and the samples a property actually checks. For example, `a |=> ##1 b` checks `b` two ticks after `a` matches.

```sh
build/kirima-lint --config examples/sva-formal.toml checks.sv
```

The eighth check, `KL-SVA-012`, concerns a [version-specific difference in decision timing](docs/EVALUATION.md#sva-formal). Add `--check KL-SVA-012` only to review the `kirimasim-formal` fork at `38d1670` with `svlang 6c25f24`. All eight checks are off by default.

### Nine coverage checks from kirimasim-unr

[Six RTL and three cover checks](docs/rules/README.md#unr-coverage) flag hard-to-hit branches, states and toggle directions, as well as contradictory or repeated coverage predicates. For example, `q == 2'd2 && q[0]` cannot match at one sample.

```sh
build/kirima-lint --config examples/rtl-unr.toml dut.sv
build/kirima-lint --config examples/tb-unr.toml checks.sv
```

All nine checks are opt-in advice. For `cover property` inside the DUT, run both configurations separately on that file. The [evaluation on UNR fixtures](docs/EVALUATION.md#unr-coverage) explains four-state-only branches and what to review before excluding a goal.

### Ten checks from kirimasim-uvm-ddr mutation tests

[Six RTL and four testbench checks](docs/rules/README.md#ddr) review partial row comparisons, address bit order, clear priority, READY and write strobes, time precision and disabled decisions. For example, `wstrb | {8{wlast}}` enables even masked bytes on the last beat.

```sh
build/kirima-lint --config examples/rtl-ddr.toml dut.sv
build/kirima-lint --config examples/tb-ddr.toml tb.sv
```

All ten are opt-in advice. The [mutation results and reproduction steps](docs/EVALUATION.md#ddr) explain which findings need a design specification to interpret.

### Nine checks from kirimasim-uvm-template

[Six RTL and two coverage checks](docs/rules/README.md#template) review byte masks, DMA addresses, upper bits on the register read path, individual clears and coverage accounting. For example, bitwise OR loses a carry when the base and index share a set bit.

```sh
build/kirima-lint --config examples/rtl-template.toml dut.sv
build/kirima-lint --config examples/tb-template.toml coverage.sv
```

The ninth check, [DPI-C compatibility](examples/tb-template-074.toml), targets kirimasim 0.7.4. All nine are opt-in advice. The [five builds and 40 mutations](docs/EVALUATION.md#template) also exercise the existing clear-priority and counter checks.

### Twelve checks from kirima-uvm

[Configuration, response, register and recording checks](docs/rules/README.md#kirima-uvm) identify calls whose effects can change across libraries. For example, `set_show_max(0)` shows all field miscompares in Accellera UVM 2020.3.2 and hides them in Kirima UVM fix mode. Check the comparison result in both cases.

```sh
build/kirima-lint --config examples/tb-kirima-uvm.toml -f tb.f
```

Include the UVM package, include paths and project sources in `tb.f`. All twelve checks are opt-in advice. Use `--profile tb --check KL-UVM-013` to select just one. [Configuration](examples/tb-kirima-uvm.toml) · [Evaluation with both libraries](docs/EVALUATION.md#kirima-uvm)

### Eleven checks from six kirimasim projects

[Rule details](docs/rules/README.md#series-verification) · [Cases and reproduction](docs/EVALUATION.md#series-verification)

Check for dropped responses to consecutive requests, assertions that repeat their assumptions and missing test inputs. All eleven checks are opt-in advice. Select the separate AMS configuration only for designs that use bridge lookup.

```sh
build/kirima-lint --config examples/rtl-series.toml design.sv
build/kirima-lint --config examples/tb-series.toml tb.sv
build/kirima-lint --config examples/tb-ams.toml bridge.sv
```

### Ten checks for signal values, stimulus timing and UVM test completion

Widening a sum after storing it in a narrow signal cannot recover a lost carry. `KL-RTL-053` traces the widened value back to the addition. The TB checks cover reset release on the sampling edge, insufficient time before a `$setup` reference edge and tests that can end with expected transactions still in the queue.

[Detection criteria and guides](docs/rules/README.md#verification) · [Project trials and reproduction](docs/EVALUATION.md#verification)

```sh
build/kirima-lint --config examples/rtl-verification.toml -f rtl.f
build/kirima-lint --config examples/tb-verification.toml -f tb.f
```

All ten checks are optional. Use `--profile tb --check KL-TB-023` to select just the reset check.

### Six checks for inactive verification code

[Rule details](docs/rules/README.md#runtime) · [Evaluation and reproduction](docs/EVALUATION.md#runtime)

Look for testbench code that runs without monitoring or measuring what it should. Examples include a `disable fork` that also ends a monitor, an assertion disabled after reset is released and a covergroup that is never sampled. All six checks are opt-in advice.

```sh
build/kirima-lint --config examples/tb-runtime.toml -f tb.f
```

`KL-COV-011` searches every analyzed source for `sample()` calls. Include the whole testbench in `tb.f`.

### Six checks from RISC-V SoC verification

A timer interrupt becomes pending **at** its deadline. The PLIC requires priority **above** its threshold. The RTL configuration checks both comparisons. The TB configuration checks unused CV-X-IF ports, one-cycle response properties and termination before an assertion can report a failure.

```sh
build/kirima-lint --config examples/rtl-riscv.toml -f rtl.f
build/kirima-lint --config examples/tb-riscv.toml -f tb.f
```

The `always_comb` check for non-convergence on kirimasim 0.7.5 VM has a [separate configuration](examples/rtl-kirimasim-075.toml). All six checks are optional. [Detection criteria](docs/rules/README.md#soc) · [Revision comparisons and mutations](docs/EVALUATION.md#soc)

### Ten checks from the LSI verification handbook

Find an arrival order that reverses when a count wraps, an APB transfer that completes during reset and a limit check that passes an unknown output. The checks come from faults and tool differences recorded in the examples of the [LSI verification handbook](https://github.com/kurochan001/lsi-verification-handbook).

```sh
build/kirima-lint --config examples/rtl-handbook.toml -f rtl.f
build/kirima-lint --config examples/tb-handbook.toml -f tb.f
```

Select [tb-verilator.toml](examples/tb-verilator.toml) or [tb-yosys.toml](examples/tb-yosys.toml) for constructs that the respective tool gets wrong. All ten checks are opt-in advice. [Detection criteria](docs/rules/README.md#handbook) · [Comparison of revisions](docs/EVALUATION.md#handbook)

### Eleven checks for values and ordering set by the language

[Rule details](docs/rules/README.md#semantics) · [Evaluation and reproduction](docs/EVALUATION.md#semantics)

Look for legal code that often behaves differently from what its author expects. For example, `#(5 / 2)` waits for 2 time units, not 2.5. Other checks cover static initializers that run only once, a `wait fork` that also waits for an endless monitor and a `##[1:$]` that never reports a missing response. All eleven checks are opt-in advice.

```sh
build/kirima-lint --config examples/rtl-semantics.toml -f rtl.f
build/kirima-lint --config examples/tb-semantics.toml -f tb.f
```

### Eleven checks from test fixes and tool differences in kirimasim-tests

[Rule details](docs/rules/README.md#suite-findings) · [Comparison of revisions and tool results](docs/EVALUATION.md#suite-findings)

These checks come from issues and test fixes in kirimasim-tests and from its records of where tools differ from the standard. They look for mistakes that can also occur in your code, such as a test that never ends because nothing calls `$finish`, a change that a waiting process can miss and a failed `$cast` hidden by `void'(…)`. Four of them cover constructs that Icarus Verilog 13.0 or Verilator 5.052 and 5.054 accept but evaluate incorrectly. All eleven checks are opt-in advice.

```sh
build/kirima-lint --config examples/rtl-suite.toml -f rtl.f
build/kirima-lint --config examples/tb-suite.toml -f tb.f
```

### Seven checks for differences in UVM library behavior

[Rule details](docs/rules/README.md#uvm-suite) · [Evaluation with three libraries](docs/EVALUATION.md#uvm-suite)

These checks come from differences between the standard and UVM libraries found by kirimasim-uvm-tests. For example, Accellera UVM 2020.3.2 keeps running after `uvm_report_error` in `end_of_elaboration_phase` and discards the values changed by `encode` and `decode` in `uvm_reg_cbs`. Another check finds methods that reuse the name of a non-virtual method in `uvm_pkg`.

```sh
build/kirima-lint --config examples/tb-uvm-suite.toml -f tb.f
```

All seven checks are opt-in. The six `KL-UVM` rules are advice. `KL-TB-054` is a warning because selections such as `(this.r).owner` are outside the standard grammar, so a finding gives exit 1.

### Fifteen checks from kirimasim's verification and issues

[Rule details](docs/rules/README.md#issues) · [Evaluation and reproduction](docs/EVALUATION.md#issues)

Look for patterns that came up while verifying the [kirimasim](https://github.com/kurochan001/kirimasim) simulator. For example, a task that waits for a change of its own `input` argument never returns. A `foreach` constraint on `a[i + 1]` makes `randomize()` fail at the last element. An `ignore_bins` that covers every value of another bin removes that bin, so coverage can reach 100% without it. All fifteen checks are opt-in advice and apply to any simulator.

```sh
build/kirima-lint --config examples/rtl-issues.toml -f rtl.f
build/kirima-lint --config examples/tb-issues.toml -f tb.f
```

### Three checks for comparisons decided by constants and X

[Rule details](docs/rules/README.md#constant) · [Evaluation with public code](docs/EVALUATION.md#constant)

With an 8-bit `cnt`, `~cnt == 0` is always false because `cnt` is extended to 32 bits before `~`. `125_000_000 * 30` exceeds 32 bits and becomes negative. `data inside {8'h00, 'x}` holds for every value. These checks look for the three forms, which were found in public code.

```sh
build/kirima-lint --config examples/rtl-constant.toml -f rtl.f
build/kirima-lint --config examples/tb-constant.toml -f tb.f
```

All three checks are opt-in advice.

### Using the results

| Goal | Guide |
|---|---|
| Look up a diagnostic by ID or symptom | [Illustrated examples and controls for all 206 rules (Japanese)](docs/rules/guide/README.md) |
| Distinguish known debt from time-limited exceptions | [`--baseline` and `--waivers`](docs/POLICY.md) |
| Check source ranges and preview changes for an editor | [Verify a saved report](docs/EDITOR.md) · [JSON schema](schemas/report.schema.json) |
| Decide whether to start a regression | [Run and recheck the lint gate](docs/GATE.md) |
| Send results to another tool | [SARIF 2.1.0](docs/SARIF.md) |
| Review one finding | [Evidence, choices and retesting](docs/REVIEW.md) |

### Saved reports and schema validation

Some saved-report tests skip when Python lacks `jsonschema`. CTest uses the interpreter selected during CMake configuration. To select a dedicated test environment, run the following from the repository root.

```bash
python3 -m venv build/venv
build/venv/bin/python -m pip install jsonschema==4.25.1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE="$PWD/build/venv/bin/python"
cmake --build build --parallel 4
KL_FULL_MATRIX=1 ctest --test-dir build --output-on-failure
```

For [SARIF validation](docs/SARIF.md), use this Python environment and set `KL_SARIF_SCHEMA` to the absolute path of the local copy of the official schema before running CTest.

### Sanitizer builds

With Clang or GCC and the corresponding runtimes, enable AddressSanitizer and UndefinedBehaviorSanitizer for the CLI and dependencies built from source. Use a separate build directory. The macOS CI configuration uses these options.

```bash
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Release -DKL_SANITIZE=ON -DKL_WITH_TIDY=OFF
cmake --build build-sanitize --parallel 3
ctest --test-dir build-sanitize --output-on-failure
```

The CLI reports an internal failure (exit 3) if slang loses the configured language version, top, parameter overrides or default time scale. Run the [CLI regressions](tests/test_cli.py) when changing build settings.

## When would it help?

Consider this comparison in a scoreboard.

```systemverilog
if (got != exp) $error("mismatch");
```

If `got` is `8'b0000_000x` and `exp` is `8'b0000_0000`, the result of `!=` is X. The `if` branch only runs on true, so `$error` is skipped.

**Should matching X/Z bits count as equal?** The table varies only the low bit and holds all other bits at zero.

| Low bits of `got` and `exp` | Original `!=` result | Compare with `!==` | Reject any X/Z |
|---|---|---|---|
| `0` and `0` | 0 | Match | Match |
| `1` and `0` | 1 | Error | Error |
| `X` and `0` | X (missed mismatch) | Error | Error |
| `X` and `X` | X (branch skipped) | Match | Error |
| `X` and `Z` | X (missed mismatch) | Error | Error |

To reject any X/Z, test both operands with `$isunknown({got, exp})` before comparing them, as in [`check_known`](tests/editor/tb/check.sv).

## Four diagnostics to try first

| ID | Code to examine | What the diagnostic explains |
|---|---|---|
| `KL-RTL-001` | `sample[7:0] >>> 1` | Where a part-select loses the signedness of its source |
| `KL-TB-001` | `if (got != exp)` | Which four-state inputs can bypass the error report |
| `KL-RAND-001` | `assert (tr.randomize())` | How skipping assertion expression evaluation can also remove stimulus |
| `KL-RAND-002` | `randomize() with { addr == addr; }` | Why both operands refer to the same member and ignore the caller's value |

Use `rtl` for the shift and `tb` for the other three examples. The CLI groups related slang warnings into one finding and retains their original IDs and locations in JSON.

See [29 common pitfalls](docs/PITFALLS.md) for check selection and controls. The [development plan](docs/PLAN.md) covers P0–P7 exit criteria, VS Code integration and regression testing.

## License

Copyright (c) 2026 The kirima-lint Authors

Unless otherwise noted, kirima-lint is licensed under the [Apache License 2.0 with LLVM Exceptions](LICENSE) (`Apache-2.0 WITH LLVM-exception`). An [English reading copy](LICENSE.md) and an [unofficial Japanese translation](LICENSE.ja.md) are also available.
