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

## Combining settings

- Pass `--config` once. Only the listed keys are accepted. Defines accept `"NAME"` or `"NAME=VALUE"`. Parameters require `"NAME=VALUE"`. Unknown keys, type errors, duplicate keys and unsupported versions return 2.
- Supply each `-G` name once across `parameters`, file lists and CLI flags. A duplicate produces `KL-INPUT`. A simple name such as `-GW=8` must reach a value parameter on at least one elaborated top. Misspelled names, matches to type parameters alone, conflicts with another top's `localparam` and competing hierarchical overrides that prevent application produce `KL-ELAB`. Both errors give exit code 2 and an incomplete gate.
- Use `--top selected -GW=8` to select a top. Use a hierarchical path such as `-Gtop.u.W=8` for a child instance. Slang resolves these paths. [Control cases](../tests/test_cli.py) also check the resulting width conversions.
- Apply configuration flags first, followed by the expanded `fileLists`, `sources` and CLI arguments. Array order is significant. Explicit CLI `--profile`, `--std`, `--top`, `--timescale` and `--synthesis` override defaults regardless of argument order. Supply at most one alternate file order across all settings.
- Choose output format, language, baseline and waivers at the CLI. Project files cannot execute commands or load another TOML configuration.
- `configSha256` represents effective settings and matches an equivalent CLI invocation. JSON also records paths and SHA-256 hashes of configuration files and nested file lists in `setupFiles`. Invalidate saved results even after a comment-only change.
