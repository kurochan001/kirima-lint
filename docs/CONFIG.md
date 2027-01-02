# Reuse a lint configuration

[日本語](CONFIG.ja.md) · [README](../README.md) · [Mixed project](../tests/editor/lint.toml)

```sh
build/kirima-lint --config tests/editor/lint.toml --lang ja --format json
build/kirima-lint --config tests/editor/lint.toml --format sarif
```

Both commands emit one RTL warning and one testbench warning and exit with 1. Resolve relative paths in each configuration or file list from its containing directory. Report paths use the CLI working directory.

```toml
version = 1
profile = "mixed"
rtlDirs = ["rtl"]
tbDirs = ["tb"]
sources = ["rtl/shift.sv", "tb/check.sv"]
```

## Scope in mixed mode

The `mixed` profile selects checks for each file. The example above reports `KL-RTL-001` in `rtl/shift.sv` and `KL-TB-001` in `tb/check.sv`. Inspect `inputs[].role` in the JSON report.

| TOML key | CLI | `role` | Checks |
|---|---|---|---|
| `rtlDirs` | `--rtl-dir` | `rtl` | Common and RTL |
| `tbDirs` | `--tb-dir` | `tb` | Common and testbench |
| `sharedDirs` | `--shared-dir` | `shared` | Common only |
| `externalDirs` | `--external-dir` | `external` | Common only, counted separately |
| No matching directory | — | `unclassified` | Common only |

Repeat directory options as needed. **External directories take precedence.** Otherwise the deepest matching physical directory wins. For example, if `rtl/shared` is shared, its headers keep that role when included from RTL. Macros use their invocation site. New external warnings also affect the gate.

In the [mixed-profile test](../tests/test_mixed.py), each directory below contains an `m.sv` with the same `if (a != b) $fatal;` statement. Only `tb/m.sv` triggers `KL-TB-001`.

![Within tb, sub is shared and sub/rtl is RTL. The deepest match wins unless an external directory applies. tb2 is outside tb.](images/mixed-roles.svg)

Specifying an RTL or TB directory without any matching input makes the run incomplete. With neither role selected, `mixed` runs common checks only and sets `checks.rules` to `disabled` in JSON. In the standalone `rtl` and `tb` profiles, `--external-dir` separates counts while keeping profile checks enabled.

## Configuration keys and CLI equivalents

`version = 1` is required. All directory keys above take arrays of strings.

| Purpose | TOML key | Type | CLI |
|---|---|---|---|
| Profile and language | `profile`, `standard` | String | `--profile`, `--std` |
| Top and time scale | `top`, `timescale` | String | `--top`, `--timescale` |
| Synthesis policy | `synthesis` | String | `--synthesis` |
| Alternate file list | `timeOrder` | String | `--time-order` |
| Single compilation unit | `singleUnit` | Boolean | `--single-unit` |
| Include search paths | `includeDirs` | String array | `-I` |
| Defines and parameters | `defines`, `parameters` | String array | `-D`, `-G` |
| Additional checks | `optionalChecks`, `tidy` | String array | `--check`, `--tidy` |
| File lists and sources | `fileLists`, `sources` | String array | `-f`, positional arguments |

## Check selection and constraints

- Choose `"1800-2023"` (default), `"1800-2017"` or `"1364-2005"` for `standard`.
- `synthesis = "portable"` requires `rtl` or `mixed` with `rtlDirs`. The default is `"none"`.
- Choose [rule IDs for the selected roles](rules/README.md#rule-index) in `optionalChecks`. For example, add `optionalChecks = ["KL-RTL-005", "KL-SVA-001"]` to the mixed configuration above.
- Only `tb` supports `timeOrder`. Supply a [list of the same sources in a different order](rules/README.md#time-order) to enable `KL-TB-008`. The ID alone is insufficient.

<a name="check-sets"></a>

## 38 sample configurations by task

Each TOML file in `examples/` selects a profile and additional checks. Supply sources on the command line. For example, combine the four design quality checks with the two reconvergence checks on the included CDC circuit.

```sh
build/kirima-lint --config examples/rtl-quality.toml \
  --check KL-RTL-019 --check KL-RTL-020 --format json examples/cdc.sv
```

`configuration.optionalChecks` lists six IDs, `KL-RTL-015` through `020`. The circuit produces one advisory each for `017`, `019` and `020` and exits with 0. To combine configurations, put the desired IDs in a single `optionalChecks` array or add individual `--check` options as above.

| Profile | Configuration | Use case | Enabled checks |
|---|---|---|---|
| `rtl` | [rtl-quality.toml](../examples/rtl-quality.toml) | Clock and reset, bus transfer, port order | `KL-RTL-015`–`018` |
| `rtl` | [cdc.toml](../examples/cdc.toml) | Multi-bit transfers and reconvergence | `KL-RTL-017`, `019`, `020` |
| `rtl` | [cdc-stages.toml](../examples/cdc-stages.toml) | First-stage synchronizers and surrounding logic | `KL-RTL-021`–`024` |
| `rtl` | [rtl-behavior.toml](../examples/rtl-behavior.toml) | Write order, sensitivity lists, conditions, indices | `KL-RTL-025`–`030` |
| `rtl` | [rtl-pitfalls.toml](../examples/rtl-pitfalls.toml) | Array order and carry loss | `KL-RTL-031`–`032` |
| `rtl` | [rtl-unr.toml](../examples/rtl-unr.toml) | Uncovered RTL | `KL-RTL-033`–`038` |
| `rtl` | [rtl-ddr.toml](../examples/rtl-ddr.toml) | Slices, priority and AXI | `KL-RTL-039`–`044` |
| `rtl` | [rtl-template.toml](../examples/rtl-template.toml) | DMA, addresses and registers | `KL-RTL-045`–`050` |
| `rtl` | [rtl-series.toml](../examples/rtl-series.toml) | Combinational loops and consecutive requests | `KL-RTL-051`–`052` |
| `rtl` | [rtl-verification.toml](../examples/rtl-verification.toml) | Carry loss and high impedance | `KL-RTL-053`–`054` |
| `rtl` | [rtl-riscv.toml](../examples/rtl-riscv.toml) | RISC-V timer and PLIC thresholds | `KL-RTL-055`, `KL-RTL-057` |
| `rtl` | [rtl-kirimasim-075.toml](../examples/rtl-kirimasim-075.toml) | Mux compatibility with kirimasim 0.7.5 VM | `KL-RTL-056` |
| `rtl` | [rtl-handbook.toml](../examples/rtl-handbook.toml) | Order numbers, partial loops, reevaluation and transfers during reset | `KL-RTL-058`–`062` |
| `rtl` | [rtl-semantics.toml](../examples/rtl-semantics.toml) | Stream alignment | `KL-RTL-063` |
| `rtl` | [rtl-issues.toml](../examples/rtl-issues.toml) | Changes missed during a delay and shared loop variables | `KL-RTL-064`–`065` |
| `rtl` | [rtl-suite.toml](../examples/rtl-suite.toml) | Later assignments, untyped parameters and tool differences | `KL-RTL-066`–`069` |
| `rtl` | [rtl-constant.toml](../examples/rtl-constant.toml) | Comparisons after a widened `~` and constants beyond 32 bits | `KL-RTL-070`–`071` |
| `tb` | [tb-pitfalls.toml](../examples/tb-pitfalls.toml) | Processes, arrays, randomization, SVA and coverage | `KL-TB-010`–`012`, `KL-RAND-003`–`004`, `KL-SVA-003`–`004`, `KL-COV-002`–`003` |
| `tb` | [uvm-contracts.toml](../examples/uvm-contracts.toml) | UVM calls and conditions | `KL-UVM-004`–`009`, `KL-TB-013` |
| `tb` | [sva-formal.toml](../examples/sva-formal.toml) | Assumptions and sampling | `KL-SVA-005`–`011` |
| `tb` | [tb-unr.toml](../examples/tb-unr.toml) | Named cover properties and sampling | `KL-COV-004`–`006` |
| `tb` | [tb-ddr.toml](../examples/tb-ddr.toml) | Time arithmetic and verdicts | `KL-TB-014`–`017` |
| `tb` | [tb-template.toml](../examples/tb-template.toml) | Coverage accounting | `KL-COV-007`–`008` |
| `tb` | [tb-template-074.toml](../examples/tb-template-074.toml) | DPI-C slices (kirimasim 0.7.4) | `KL-TB-018` |
| `tb` | [tb-kirima-uvm.toml](../examples/tb-kirima-uvm.toml) | UVM configuration, responses, registers and recording | `KL-UVM-010`–`021` |
| `tb` | [tb-series.toml](../examples/tb-series.toml) | Test inputs and termination, sampling, assumptions and coverage | `KL-TB-019`–`020`, `KL-COV-009`–`010`, `KL-SVA-013`–`016` |
| `tb` | [tb-verification.toml](../examples/tb-verification.toml) | Races, file I/O, timing, streams and UVM | `KL-TB-021`–`025`, `KL-UVM-022`–`024` |
| `tb` | [tb-runtime.toml](../examples/tb-runtime.toml) | Loops, processes, randomization, inactive assertions and coverage | `KL-TB-026`–`028`, `KL-RAND-005`, `KL-SVA-017`, `KL-COV-011` |
| `tb` | [tb-riscv.toml](../examples/tb-riscv.toml) | CV-X-IF, test termination and fixed-latency monitors | `KL-TB-029`–`030`, `KL-SVA-018` |
| `tb` | [tb-handbook.toml](../examples/tb-handbook.toml) | Limits that pass X, fixed-width expectations and reset covers | `KL-TB-031`–`032`, `KL-COV-012` |
| `tb` | [tb-verilator.toml](../examples/tb-verilator.toml) | Sequences on Verilator 5.052 and 5.054 | `KL-SVA-019` |
| `tb` | [tb-yosys.toml](../examples/tb-yosys.toml) | Hierarchical names on Yosys 0.70 | `KL-SVA-020` |
| `tb` | [tb-semantics.toml](../examples/tb-semantics.toml) | Initialization, ordering, delays, constraints and pending responses | `KL-TB-033`–`040`, `KL-RAND-006`, `KL-SVA-021` |
| `tb` | [tb-issues.toml](../examples/tb-issues.toml) | Task arguments, object members, `disable`, end of file, constraints, excluded bins and assertion actions | `KL-TB-041`–`046`, `KL-RAND-007`–`010`, `KL-COV-013`, `KL-SVA-022`–`023` |
| `tb` | [tb-suite.toml](../examples/tb-suite.toml) | Termination, missed events, synchronous drives, casts and tool differences | `KL-TB-047`–`053` |
| `tb` | [tb-uvm-suite.toml](../examples/tb-uvm-suite.toml) | UVM library behavior found by kirimasim-uvm-tests | `KL-TB-054`, `KL-UVM-025`–`030` |
| `tb` | [tb-constant.toml](../examples/tb-constant.toml) | X and Z in an `inside` set | `KL-TB-055` |
| `tb` | [tb-ams.toml](../examples/tb-ams.toml) | AMS bridge name lookup | `KL-AMS-001` |

- The files cover 171 distinct checks. Both the design quality and CDC sets include `KL-RTL-017`. Expand each inclusive range into separate IDs in your configuration.
- For [RISC-V SoC checks](rules/README.md#soc), select `KL-SVA-018` only for a fixed one-cycle response. `KL-RTL-056` targets kirimasim 0.7.5 VM. The CLI does not detect simulator versions.
- `tb-verilator.toml` and `tb-yosys.toml` rely on behavior measured with the listed releases. For another release, review the [measured forms (Japanese)](rules/guide/KL-SVA-019.md) first.
- `rtl-suite.toml` and `tb-suite.toml` include checks for Icarus Verilog 13.0 (`KL-RTL-068`, `KL-TB-050`) and for Verilator 5.052 and 5.054 (`KL-RTL-069`, `KL-TB-051`). Remove the IDs of tools that you do not use.
- Select the remaining 24 optional checks from the [rule index](rules/README.md#rule-index). [`KL-TB-008`](rules/README.md#time-order) requires `timeOrder`. [`KL-SVA-012`](rules/README.md#sva-formal) targets the `kirimasim-formal` fork at `38d1670` and is excluded from the general `sva-formal.toml` set.
- Select [`KL-TB-018`](rules/README.md#template) for kirimasim 0.7.4 and [`KL-AMS-001`](rules/README.md#series-verification) for kirimasim-ams bridge lookup. The CLI does not detect these environments automatically.

## Combining settings

Suppose `files.f` lists `a.sv` and `lint.toml` sets `fileLists = ["files.f"]`, `sources = ["b.sv"]` and `top = "old_top"`. Running with `--config lint.toml --top new_top c.sv` overrides the top and appends the source. Check `configuration.top` and `configuration.sources` in the JSON report.

![Process flags, fileLists, sources and CLI arguments in that order. The resulting top is new_top and sources are a.sv, b.sv, c.sv.](images/config-order.svg)

- Pass `--config` once. Only the listed keys are accepted. Defines accept `"NAME"` or `"NAME=VALUE"`. Parameters require `"NAME=VALUE"`. Unknown keys, type errors, duplicate keys and unsupported versions return 2.
- Supply each `-G` name once across `parameters`, file lists and CLI flags. A duplicate produces `KL-INPUT`. A simple name such as `-GW=8` must reach a value parameter on at least one elaborated top. Misspelled names, matches to type parameters alone, conflicts with another top's `localparam` and competing hierarchical overrides that prevent application produce `KL-ELAB`. Both errors give exit code 2 and an incomplete gate.
- Use `--top selected -GW=8` to select a top. Use a hierarchical path such as `-Gtop.u.W=8` for a child instance. Slang resolves these paths. [Control cases](../tests/test_cli.py) also check the resulting width conversions.
- Apply configuration flags first, followed by the expanded `fileLists`, `sources` and CLI arguments. Array order is significant. Explicit CLI `--profile`, `--std`, `--top`, `--timescale` and `--synthesis` override defaults regardless of argument order. Supply at most one alternate file order across all settings.
- Choose output format, language, baseline and waivers at the CLI. Project files cannot execute commands or load another TOML configuration.
- `configSha256` represents effective settings and matches an equivalent CLI invocation. JSON also records paths and SHA-256 hashes of configuration files and nested file lists in `setupFiles`. Invalidate saved results even after a comment-only change.
