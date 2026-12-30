# Verify a saved lint report

[日本語](EDITOR.ja.md) · [Development plan](PLAN.md#vscode-plan) · [JSON schema](../schemas/report.schema.json)

Use [the fixtures](../tests/editor/) as the workspace. The read-only check works without building kirima-lint. Run these commands at the repository root with Python 3.9 or newer and the CI dependency `jsonschema==4.25.1`.

```sh
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json tests/editor/tb/report.ja.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/rtl/selected.json tests/editor/rtl/report.en.json
```

The verifier returns 0 with UTF-16 ranges on success and 2 without ranges on failure. Both fixtures have a lint gate of `fail`. Each directory has the report in both languages.

| Input | Single finding | Text | Zero-based line, start and end |
|---|---|---|---|
| [tb/check.sv](../tests/editor/tb/check.sv) | KL-TB-001 | `got != exp` | 2, 8, 18 |
| [rtl/shift.sv](../tests/editor/rtl/shift.sv) | KL-RTL-001 | `sample[7:0]` | 3, 13, 24 |

The `check_known` task and assignment to `b` are controls. Regenerate each report with the CLI as follows. Each command emits one warning and returns 1. The tests compare all fields with the saved reports.

```sh
cd tests/editor
../../build/kirima-lint --profile tb --lang ja --format json tb/check.sv
../../build/kirima-lint --profile rtl --lang en --format json rtl/shift.sv
```

## Reader contract

1. Retain `tool`, `profile`, `configuration`, `inputs` and any `setupFiles` independently for the selected run, as in `selected.json`. Deriving expectations from an incoming report defeats the cross-run check. The hashes check consistency only. They do not establish authorship.
2. Check the version and schema. Exit codes 2 and 3 mean `gate: "incomplete"`. Codes 0 and 1 mean pass and fail. Known debt and waivers can yield a passing gate with `clean` false. Render messages as plain text.
3. Compute `configSha256` over a JSON object with exactly `tool`, `profile` and `configuration`. Sort object keys recursively, preserve array order and encode compact UTF-8 without a trailing newline. Keep non-ASCII characters literal and use required JSON escapes. See `config_hash` in the [reader](../tools/verify_report.py). Language and output format are excluded. File lists contribute expanded settings. Optional `policyFiles` records the path and digest for the baseline and waivers.
4. Resolve paths relative to the CLI working directory. Compare the original bytes of every source and include in `inputs` and all policy files against the 64 lowercase hexadecimal SHA-256 digits. Rerun to detect changed search results, file lists, symlink targets or expired waivers. Disable highlighting for paths outside the root, unsaved edits and superseded runs.
5. Both `location` and `relatedLocations` use physical, one-based lines and UTF-8 byte columns with an exclusive end. Count tabs as one byte, an initial BOM as three bytes and CRLF as one newline. Verify both character boundaries and remove the initial BOM before counting UTF-16 code units. For null locations or `unmappedReason`, show the reason and disable navigation.

When a source spelling differs from the file read by the parser, `configuration.sourceAliases` maps that spelling to the physical path. The reader checks links within the workspace against this mapping. Redirecting a link or leaving the workspace fails verification even if the original target still exists.

Each including file lists the expanded spelling `name` and resolved `path` in `inputs[].includes`. Pairs are unique per file, including references skipped by include guards. The reader searches the parent directory first, then `includeDirs` in order. A new earlier match invalidates the report even if the old header remains unchanged.

Use workspace-relative header names and literal search directories with the reference tools. Verification declines absolute header names, system headers, wildcard searches and older reports whose inputs cannot be traced from the sources. Check the configuration and rerun lint.

This verifier works on saved files. Document versions, highlighting, hovers and lint on save belong to the [kirimasim-vscode plan](https://github.com/kurochan001/kirimasim-vscode/blob/a296db689e9060808015808275856f1d1411721a/docs/lint.ja.md).

## Comparison previews

For `KL-TB-001`, the optional `remedies` array records the intent, side effect, original expression and replacement for each choice. This applies to new project findings comparing two simple names of equal width on one line. Macros, comments and complex operands are excluded to preserve comments and avoid repeated evaluation.

| ID | Intent | Effect |
|---|---|---|
| `reject-unknown` | Detect X/Z on either side with `$isunknown` | Matching X/Z bits also fail |
| `match-unknown` | Compare each bit with `!==` | Identical uninitialized values can pass |

The verifier reconstructs supported replacements from the verified expression. The CLI and verifier are read-only. An editor should ask the user to choose an intent and review the diff, recheck all inputs and document versions, then rerun lint with the same settings after an accepted change.
