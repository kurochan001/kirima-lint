# Check lint before a regression

[日本語](GATE.ja.md) · [Configuration](CONFIG.md) · [Verify a report](EDITOR.md)

`tools/lint_gate.py` launches an explicitly selected local CLI once and emits a JSON object with a single `lint` field. It never starts DUT tests. Use Python 3.12 or newer with `jsonschema==4.25.1`.

```sh
python3 tools/lint_gate.py run --root . --cli build/kirima-lint \
  --config tests/editor/lint.toml --out build/run-001
python3 tools/lint_gate.py check --root . --selected build/run-001/selected.json \
  build/run-001/report.json
```

Expect two warnings and exit code 1 from each command. The second command only verifies the saved result. Use a new output directory for each run.

## Reading the gate

![An incomplete run returns 2 or 3. Otherwise new warnings or errors give 1 and a pass gives 0.](images/lint-gate.svg)

| Exit code | Gate | Caller action |
|---|---|---|
| 0 | pass | Proceed according to policy. Advice, known debt and waivers keep `clean` false. |
| 1 | fail | Record lint failure. Mark DUT tests as unexecuted if the gate blocks them. |
| 2 | incomplete | Check input, configuration, analysis, stale data and existing output directories. |
| 3 | incomplete | Check the executable, timeout, internal errors and requested tool failures. |

See [the `gate` and `clean` table](POLICY.md) for examples of passing reports with outstanding findings.

## Saving and checking a run

- Resolve `--cli` and `--out` from the caller's working directory. Resolve `--config`, `--baseline` and `--waivers` from `--root`. Place all inputs, external libraries, setup and policy files under the verified root. Select a trusted executable. The CLI timeout defaults to 300 seconds.
- The runner saves stdout as `report.json`. Only a complete, verified run produces `selected.json` containing settings, inputs, the SHA-256 of the report bytes and the observed CLI exit code. Nonempty stderr goes to `stderr.txt`. Existing directories are never overwritten.
- Recheck against the chosen run's trusted `selected.json`. Replacing both files can defeat this consistency check. Rerun for expired waivers, changed inputs and new headers that alter include resolution.
- Consumers can record `reportSha256`, `configSha256`, `gate`, `exitCode` and a report reference alongside the design revision. This tool does not register results in kirimasim-regress or kirima-db.
