# kirima-lint

We use AI to assist development. People decide specifications and acceptance. [AI policy](AI_POLICY.md)

Do not run, compare, reverse engineer or inspect commercial simulators or other commercial programs for comparison or verification, or ask others to do so. Do not use or post their output or diagnostics, including third-party results, anonymized summaries, attachments or links.

[Development plan](docs/PLAN.md) · [VS Code integration plan](docs/PLAN.md#vscode-plan) · [日本語](README.ja.md) · [開発計画](docs/PLAN.ja.md)

[Implementation status](docs/PLAN.md#prototype-status) · [Verify saved reports](docs/EDITOR.md) · [Reuse a lint configuration](docs/CONFIG.md) · [Regression gate](docs/GATE.md) · [SARIF](docs/SARIF.md) · [Review one finding](docs/REVIEW.md)

kirima-lint is a static analysis tool under development for synthesizable Verilog and SystemVerilog RTL and for SystemVerilog testbenches. It will flag code that compiles but can produce an unintended result or let a test miss a failure.

**Build the development CLI from source** to try the initial RTL and testbench checks. There is no binary release yet.

## Build and run

Use CMake 3.28 or later, a C++20 compiler, Python 3.9 or later and Git. SHA-256 uses CommonCrypto on macOS and OpenSSL development files (`libssl-dev` on Ubuntu) elsewhere. The first configure step downloads a pinned slang revision and dependencies.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
build/kirima-lint --profile rtl tests/cases/shift.sv
build/kirima-lint --profile tb --lang ja --format json tests/cases/compare.sv
```

Each of the last two commands intentionally emits one warning and exits with 1. A pass returns 0, incomplete input or analysis returns 2, and a tool failure returns 3. See `build/kirima-lint --help`, the [rule specifications](docs/rules/README.md) and the [JSON schema](schemas/report.schema.json).

Paths in a file list passed with `-f` are relative to the containing list. Lists support `-I`, `-D`, `-G`, `+incdir+`, `+define+` and nested `-f` options. Each file is a separate compilation unit unless you use `--single-unit`. The `mixed` profile defaults to common checks.

Classify RTL and testbench inputs in the same elaboration with directory options. This example emits two warnings.

```sh
build/kirima-lint --profile mixed --rtl-dir tests/editor/rtl --tb-dir tests/editor/tb \
  --format json tests/editor/rtl/shift.sv tests/editor/tb/check.sv
```

Repeat `--rtl-dir`, `--tb-dir` and `--shared-dir` as needed. The deepest physical directory wins. An enclosing `--external-dir` always takes precedence. In mixed mode shared, unclassified and external files receive only common checks. Requesting an RTL or TB role without matching inputs makes the run incomplete. Headers use their own paths and macros use the invocation site. Inspect `inputs[].role` in JSON. Source-order comparison requires `tb`.

Use `--timescale 1ns/1ps` to supply a default time unit and precision. With `--external-dir vendor`, JSON distinguishes external findings in `scope` and `counts`. External warnings and errors still affect the gate.

Select optional advice individually with `--check KL-RTL-005` and other IDs in the rule notes.

Use e.g. `--tidy NoCaseX` to run a slang-tidy check on the same analysis. Advice alone passes. Configure with `-DKL_WITH_TIDY=OFF` to omit the integration. Original slang and slang-tidy messages remain in English.

Use `--baseline` for known debt and `--waivers` for time-limited exceptions. See [first review and differential checks](docs/POLICY.md) for examples.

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

If `got` is `8'b0000_000x` and `exp` is `8'b0000_0000`, the comparison returns X and the test reports no error. **Should any X or Z fail the check, or should identical X or Z values in corresponding bits match?** The answer determines whether to add an explicit `$isunknown` check or use `!==` alone.

## First four diagnostics

| ID | Code to examine | What the diagnostic should explain |
|---|---|---|
| `KL-RTL-001` | `sample[7:0] >>> 1` | Where a part-select loses the signedness of its source |
| `KL-TB-001` | `if (got != exp)` | Which four-state inputs can bypass the error report |
| `KL-RAND-001` | `assert (tr.randomize())` | How skipping assertion expression evaluation can also remove stimulus |
| `KL-RAND-002` | `randomize() with { addr == addr; }` | Why both operands refer to the same member and ignore the caller's value |

All four checks are available. Use `rtl` for the shift and `tb` for the other three. Grouped slang diagnostics retain their original IDs and locations in JSON. Use `--profile rtl --synthesis portable` to check for delays, dynamic allocation and file operations.

The [development plan](docs/PLAN.md) includes the four examples, synthesis and verification policies, milestones P0 through P7, tests for false positives and proposed integrations with VS Code, regression testing and AI review.

The [plan for common pitfalls](docs/PITFALLS.md) prioritizes 29 cases and gives controls for avoiding false positives.

## License

Copyright (c) 2026 The kirima-lint Authors

Unless otherwise noted, kirima-lint is licensed under the [Apache License 2.0 with LLVM Exceptions](LICENSE) (`Apache-2.0 WITH LLVM-exception`). An [English reading copy](LICENSE.md) and an [unofficial Japanese translation](LICENSE.ja.md) are also available.
