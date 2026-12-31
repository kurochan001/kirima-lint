# Managing known debt and waivers

[日本語](POLICY.ja.md) · [README](../README.md) · [Input schema](../schemas/policy.schema.json)

## Reading `gate` and `clean`

The `gate` field records the policy decision. A run is `clean` only when analysis finishes with zero findings, including known debt and waivers.

| Report contents | Finding `status` | `gate` | `clean` | Exit code |
|---|---|---|---|---:|
| No findings | — | `pass` | `true` | 0 |
| New advice only | `new` | `pass` | `false` | 0 |
| Only warnings in the reviewed baseline | `known-debt` | `pass` | `false` | 0 |
| Only warnings with active waivers | `waived` | `pass` | `false` | 0 |
| At least one new warning | Includes `new` | `fail` | `false` | 1 |
| Incomplete analysis | Matching skipped | `incomplete` | `false` | 2 or 3 |

The [mixed report](../tests/editor/project/en/report.json) contains one known finding, one waived finding and one new warning. Resolving just the new warning leaves two findings, so `clean` stays `false`.

![The run fails with one new, one known and one waived warning. Fixing the new warning passes the gate with two findings left. The clean flag becomes true when no findings remain.](images/gate-clean.svg)

## First review

Run both commands from the project root with the same options. Each example returns 1 because it finds one warning.

```sh
build/kirima-lint --profile rtl --format json tests/cases/shift.sv > report.json
build/kirima-lint --profile rtl --format baseline tests/cases/shift.sv > candidate.json
```

Review the locations and evidence. Retain only acknowledged unresolved entries from the candidate and save the reviewed file as `baseline.json`. Write candidates to a separate path. Shell redirection truncates an existing file before starting the command. Exit codes 2 and 3 produce an incomplete report that the tool rejects as a baseline.

```sh
build/kirima-lint --profile rtl --baseline baseline.json --format json tests/cases/shift.sv
```

Every run analyzes all specified inputs again. A report containing only the acknowledged warning shows `known-debt`, a passing gate, `clean` set to false and exit code 0. A new warning returns 1.

## Time-limited waivers

Use `--waivers waivers.json` for reviewed exceptions. Replace the sample `ruleId` and `fingerprint` together with the pair from the reviewed report. Listing the same target in both files is an input error.

```json
{
  "schema": "kirima-lint.waivers/1",
  "entries": [
    {
      "ruleId": "KL-RTL-001",
      "fingerprint": "0123456789abcdef0123456789abcdef",
      "reason": "Zero fill is required on this output and covered by boundary tests.",
      "reviewer": "RTL team",
      "expires": "2027-03-31"
    }
  ]
}
```

Waivers remain valid through the end of the stated UTC date. A `waived` finding keeps its review information. Check `policyNotes` for expired or unused waivers (`expired`, `unused`), unmatched baseline entries (`unmatched`) and ambiguous matches (`ambiguous`). An unused or unmatched entry does not prove resolution. Failed analyses skip matching.

## Matching limits

- The key includes the rule, pinned slang revision, configuration, relative paths, source lines for the finding and related sites, columns after indentation, semantic evidence and available instance paths. Line numbers and display language can change. Run from a consistent working directory.
- Changes within a line or in the configuration can require review. For multiline expressions and macro invocations with a resolved physical range, the key includes continuation lines with their indentation and line endings. Review entries created by older versions using the first line alone. The key cannot establish equivalence of surrounding control flow or entire macro definitions. It uses non-cryptographic hashes. Manage the authenticity of approvals in your project.
- Ambiguous occurrences stay new and are omitted from candidates. Errors and findings without usable source locations cannot be waived. Use a regular JSON report to see all findings.
- `slang/dynamic-cast-const` separates success and failure at one site. For class casts, the key includes the resolved `evidence.classPairs` when those pairs account for every original diagnostic. Any missing match falls back to the original message set. Review changes to the type pairs and entries created before this key change.

### Checking saved decisions

The [reference reader](../tools/verify_report.py) checks the policy files and counts each pair of rule ID and fingerprint in the report. If multiple findings match one entry, all of them must remain `new`. It also rejects duplicate entries, overlaps between the baseline and waivers, and results relying on an expired waiver. [Control cases](../tests/test_saved.py) repeat a comparison and verify that marking both occurrences as known fails verification.

### Identical statements in distinct declarations

The [controls](../tests/test_policy.py) compare module variables `got` and `exp` on identical lines in two tasks. Reordering the tasks preserves both matches. Renaming one task makes its finding new. Two identical lines in the same task both stay new.

Matching now includes class, function and task names where the declaration starts and ends in the same physical file. Declarations split across includes or generated entirely by macros may remain indistinguishable. **If an earlier baseline or waiver stops matching**, review the declaration and finding again. Retain the existing approvals and write candidates to a separate file.
