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

| Type | Keys |
|---|---|
| Integer | `version = 1` is required |
| String | `profile`, `standard`, `top`, `timescale`, `synthesis`, `timeOrder` (alternate file list path) |
| Boolean | `singleUnit` |
| String array | `includeDirs`, `defines`, `parameters`, `rtlDirs`, `tbDirs`, `sharedDirs`, `externalDirs`, `optionalChecks`, `tidy`, `fileLists`, `sources` |

- Pass `--config` once. Only the listed keys are accepted. Use strings such as `"NAME=VALUE"` for defines and parameter overrides. Unknown keys, type errors, duplicate keys and unsupported versions return 2.
- Supply each `-G` name once across `parameters`, file lists and CLI flags. A duplicate produces `KL-INPUT`. A simple name such as `-GW=8` must reach a value parameter on at least one elaborated top. Misspelled names, matches to type parameters alone, conflicts with another top's `localparam` and competing hierarchical overrides that prevent application produce `KL-ELAB`. Both errors give exit code 2 and an incomplete gate.
- Use `--top selected -GW=8` to select a top. Use a hierarchical path such as `-Gtop.u.W=8` for a child instance. Slang resolves these paths. [Control cases](../tests/test_cli.py) also check the resulting width conversions.
- Apply configuration flags first, followed by the expanded `fileLists`, `sources` and CLI arguments. Array order is significant. Explicit CLI `--profile`, `--std`, `--top`, `--timescale` and `--synthesis` override defaults regardless of argument order. Supply at most one alternate file order across all settings.
- Choose output format, language, baseline and waivers at the CLI. Project files cannot execute commands or load another TOML configuration.
- `configSha256` represents effective settings and matches an equivalent CLI invocation. JSON also records paths and SHA-256 hashes of configuration files and nested file lists in `setupFiles`. Invalidate saved results even after a comment-only change.
