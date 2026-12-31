# Use lint results in SARIF

[日本語](SARIF.ja.md) · [README](../README.md)

```sh
build/kirima-lint --profile tb --format sarif tests/editor/tb/check.sv > build/check.sarif
```

Expect one warning and exit code 1. The CLI writes [OASIS SARIF 2.1.0](https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/sarif-v2.1.0-os.html) to stdout. It does not upload anything. Review diagnostics and waiver justifications before sharing reports.

| CLI exit | `invocations[0].executionSuccessful` | `runs[0].properties.gate` |
|---|---|---|
| 0 | true | pass |
| 1 | true | fail |
| 2 or 3 | false | incomplete |

- Results include `ruleId`, `ruleIndex`, level and message. Advice maps to `note`, warnings to `warning` and errors to `error`. An incomplete analysis also reports errors in `toolExecutionNotifications`.
- The run properties include checks and outcome. A complete report includes the same `configSha256` as JSON. Known debt has `baselineState: "unchanged"`. Accepted external `suppressions` carry waiver reasons. All results remain in the list.
- Set `%SRCROOT%` to the CLI working directory. Paths are percent-encoded relative URIs. Columns count UTF-16 code units from one, excluding the BOM and the end of the range. Results outside the workspace, macro expansions and uncertain ranges retain a reason without a physical location. Use the original JSON for findings a location-dependent reader omits. Previews stay in JSON.

## Mapping columns across formats

On [line 6 of the mixed project sample](../tests/editor/project/tb/check.sv#L6), the comment `/* 比較 🔍 */` precedes `got != exp`. The entire prefix takes 26 UTF-8 bytes or 20 UTF-16 code units. The [editor conversion](EDITOR.md) counts both lines and columns from zero.

![got != exp spans line 6, columns 27 to 37 in JSON, line 6, columns 21 to 31 in SARIF and line 5, columns 20 to 30 in the editor. All end positions are exclusive.](images/sarif-columns.svg)

## Verification

The [range matrix](../tests/range_matrix.py) compares the editor's converted primary and related positions with SARIF URIs and regions for the four initial rules. The default suite runs 12 cases. CI selects all 720 with the same setting as this command.

```sh
KL_FULL_MATRIX=1 ctest --test-dir build -R '^sarif$' --output-on-failure
```

The matrix combines five widths, two languages, optional BOM, LF/CRLF/CR and four variants (direct, nested macro, header, control) across RTL, comparison and randomization examples. The one-bit shift keeps a separate shift-count warning even when the sign warning is resolved.

The [tests](../tests/test_sarif.py) compare exit codes, rule IDs, severity and policy status with JSON. CI downloads the [OASIS schema](https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/schemas/sarif-schema-2.1.0.json), checks a pinned SHA-256 and validates with `jsonschema`. Locally, set `KL_SARIF_SCHEMA` to the absolute path of the same file to enable schema validation.

For the [mixed runs](EVALUATION.md), the template had 2,585 results and DDR had 2,267. Both passed schema validation and matched the JSON counts by rule, outcome and configuration hash. External service rendering remains unverified.
