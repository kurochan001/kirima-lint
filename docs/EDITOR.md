# Verify a saved lint report

[日本語](EDITOR.ja.md) · [Development plan](PLAN.md#vscode-plan) · [JSON schema](../schemas/report.schema.json)

Use [the fixtures](../tests/editor/) as the workspace. The read-only check works without building kirima-lint. Run these commands at the repository root with Python 3.12 or newer and the CI dependency `jsonschema==4.25.1`.

```sh
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json tests/editor/tb/report.ja.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/rtl/selected.json tests/editor/rtl/report.en.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/random/selected.json tests/editor/random/report.ja.json
```

The verifier returns 0 with UTF-16 ranges on success and 2 without ranges on failure. All three fixtures have a lint gate of `fail`. Each directory has the report in both languages.

| Input | Rule | Text | Zero-based line, start and end |
|---|---|---|---|
| [tb/check.sv](../tests/editor/tb/check.sv) | KL-TB-001 | `got != exp` | 2, 8, 18 |
| [rtl/shift.sv](../tests/editor/rtl/shift.sv) | KL-RTL-001 | `sample[7:0]` | 3, 13, 24 |
| [random/stimulus.sv](../tests/editor/random/stimulus.sv) | KL-RAND-001 | `tr.randomize()` | 8, 24, 38 |
| Same file | KL-RAND-002 | `==` | 9, 23, 25 |

Controls include `check_known`, the assignment to `b` and the second randomization with `this.addr == local::addr`. The first call links to `assert`. The constraint's `==` links to both operands, the class member and the caller's declaration. Use `summary` for the localized short message.

Regenerating these reports produces one, one and two warnings respectively. Each command returns 1. The tests compare all fields with the saved reports.

```sh
cd tests/editor
../../build/kirima-lint --profile tb --lang ja --format json tb/check.sv
../../build/kirima-lint --profile rtl --lang en --format json rtl/shift.sv
../../build/kirima-lint --profile tb --lang ja --format json random/stimulus.sv
```

## Reader contract

1. Retain `tool`, `profile`, `configuration`, `inputs` and any `setupFiles` independently for the selected run, as in `selected.json`. Deriving expectations from an incoming report defeats the cross-run check. The hashes check consistency only. They do not establish authorship.
2. Check the version and schema. The [pre-regression gate](GATE.md) requires `reportSha256` and `exitCode` in the saved selection. Check the original report bytes and the observed CLI exit code. The reference reader rejects incomplete analyses. Completed reports with a failing gate still provide locations. Render messages as plain text.
3. Compute `configSha256` over a JSON object with exactly `tool`, `profile` and `configuration`. Sort object keys recursively, preserve array order and encode compact UTF-8 without a trailing newline. Keep non-ASCII characters literal and use required JSON escapes. See `config_hash` in the [reader](../tools/verify_report.py). Language and output format are excluded. File lists contribute expanded settings. Optional `policyFiles` records the path and digest for the baseline and waivers.
4. Resolve paths relative to the CLI working directory. Compare the original bytes of every source and include in `inputs` and all policy files against the 64 lowercase hexadecimal SHA-256 digits. Rerun to detect changed search results, file lists, symlink targets or expired waivers. Disable highlighting for paths outside the root, unsaved edits and superseded runs.
5. Both `location` and `relatedLocations` use physical, one-based lines and UTF-8 byte columns with an exclusive end. Count tabs as one byte, an initial BOM as three bytes and CRLF as one newline. Verify both character boundaries and remove the initial BOM before counting UTF-16 code units. For null locations or `unmappedReason`, show the reason and disable navigation. If the file is not valid UTF-8, convert only positions that follow plain ASCII on their line. The reference reader reports other positions in that file as `source-encoding` instead of guessing the column.

When a source spelling differs from the file read by the parser, `configuration.sourceAliases` maps that spelling to the physical path. The reader checks links within the workspace against this mapping. Redirecting a link or leaving the workspace fails verification even if the original target still exists. The reader also checks `configuration.directoryAliases` for linked classification directories. It rechecks the precedence of external directories and the role assigned by the most specific directory.

Each including file lists the expanded spelling `name` and resolved `path` in `inputs[].includes`. Pairs are unique per file, including references skipped by include guards. The reader searches the parent directory first, then `includeDirs` in order. A new earlier match invalidates the report even if the old header remains unchanged.

The [header search test](../tests/test_saved.py) adds an identical copy of `lib/deps.svh` at `priority/deps.svh`. The resolved path changes even though the bytes match, so the report must be regenerated.

![The saved run used lib/deps.svh. Adding priority/deps.svh changes the first match, so the saved report must be regenerated.](images/include-order.svg)

Use workspace-relative header names and literal search directories with the reference tools. Verification declines absolute header names, system headers, wildcard searches and older reports whose inputs cannot be traced from the sources. Check the configuration and rerun lint.

The [reader](../tools/verify_report.py) also checks `checks`, input roles, counts, [policy matches](POLICY.md), the gate and the exit code for consistency. Document versions, highlighting, hovers and lint on save belong to the [kirimasim-vscode plan](https://github.com/kurochan001/kirimasim-vscode/blob/a296db689e9060808015808275856f1d1411721a/docs/lint.md).

### Navigating macro arguments

Check each `relatedLocations` entry independently even when the primary location has `unmappedReason: "macro"`. A link can point to a caller's operator or format specifier if only argument substitutions intervene and the parsed token matches the original bytes. For example, `KL-TB-003` links a conditional's `?` to the corresponding `%s`. Formats from a definition or stringification cannot obtain a range through this mapping. Use these links only for navigation. [Tests](../tests/test_editor.py) cover nested macros and multiple arguments.

## Comparison previews

For `KL-TB-001`, the optional `remedies` array records the intent, side effect, original expression and replacement for each choice. This applies to new project findings comparing two simple names of equal width on one line. Macros, comments and complex operands are excluded to preserve comments and avoid repeated evaluation.

| ID | Intent | Effect |
|---|---|---|
| `reject-unknown` | Detect X/Z on either side with `$isunknown` | Matching X/Z bits also fail |
| `match-unknown` | Compare each bit with `!==` | Identical uninitialized values can pass |

The verifier reconstructs supported replacements from the verified expression. The CLI and verifier are read-only. An editor should ask the user to choose an intent and review the diff, recheck all inputs and document versions, then rerun lint with the same settings after an accepted change.

## Project report and change preview

The [mixed fixture](../tests/editor/project/) distinguishes files named `check.sv` under `rtl` and `tb`. Saved reports and selections under `en` and `ja` use the [regression receipt format](GATE.md). The policy entries and expiration date are synthetic fixture data.

```sh
p=tests/editor/project
python3 tools/verify_report.py --root "$p" --selected "$p/en/selected.json" "$p/en/report.json"
python3 tools/verify_report.py --root "$p" --selected "$p/en/selected.json" \
  --finding 2 --preview reject-unknown "$p/en/report.json"
```

| Number | Status | Expected view |
|---|---|---|
| 1 | `known-debt` | Navigate from the part select in `rtl/check.sv` to the declaration in `rtl/sample.svh` |
| 2 | `new` | Comparison after Japanese text and an emoji in `tb/check.sv`. UTF-16 line 5, columns 20–30 exclusive. Two choices |
| 3 | `waived` | A deliberate demonstration of an X skip in the same TB, with an expiring waiver and no previews |

Numbers are one-based indices in the original `findings` array. Select `reject-unknown` or `match-unknown` with `--preview`. The command returns input and configuration hashes, range, intent, side effect, original expression and replacement for one choice without editing the file. The [test](../tests/test_project.py) applies each change in a temporary copy, rejects the stale preview and reruns lint. The gate changes from `fail` to `pass` while known debt and the waived finding keep `clean` false.

### Why the column numbers differ

On [line 6 of `tb/check.sv`](../tests/editor/project/tb/check.sv#L6), the indentation and `/* 比較 🔍 */ if (` precede `got != exp`. Together they occupy 26 UTF-8 bytes and 20 UTF-16 code units.

![Finding 2 spans line 6, columns 27 to 37 in JSON and line 5, columns 20 to 30 in the editor. Both ranges exclude the end column.](images/source-range.svg)

| Characters before the expression | UTF-8 bytes | UTF-16 code units |
|---|---:|---:|
| ASCII spaces, punctuation and `if` | 16 | 16 |
| `比較` | 6 | 2 |
| `🔍` | 4 | 2 |
| **Total** | **26** | **20** |

The report counts from one, so the start column is `26 + 1 = 27`. The editor counts from zero, so the start is `20`. The expression contains ten ASCII characters. Both ranges stop just before the closing parenthesis.
