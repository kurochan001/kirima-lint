# Review one finding

[日本語](REVIEW.ja.md) · [Verify a report](EDITOR.md) · [Save a run](GATE.md)

`tools/review_report.py` verifies a local report against its inputs and projects one finding into `kirima-lint.review/1` JSON. It uses Python 3.12 or newer with `jsonschema==4.25.1`. It invokes no model or external service.

```sh
python3 tools/review_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json --finding 1 --lang en \
  tests/editor/tb/report.en.json
```

`--finding` starts at 1 in the original `findings` array. The first four rules separate observations, questions about intent, choices, side effects and verification steps. Unsupported, external, known, waived and unmapped findings receive no choices. Verification failure returns 2. Exit code 0 means the review was generated. Check `gate` for the lint verdict.

The projection omits full settings, source files, raw messages, waiver details and replacement strings. Paths, type names and member names can still identify a design. Review before sharing.

## Compare before and after

Use [lint_gate.py](GATE.md) to save separate runs in two source trees. Add `--after-root <updated-workspace> --after-run <updated-output-directory>` to the command for the original report.

Suppose the low bit of both `got` and `exp` is X and all other bits match. The right column shows how the [two comparison previews](EDITOR.md#comparison-previews) handle those values. `review_report.py` checks the edited file against the previews.

![When only the low bit of each value is X and the other bits match, reject-unknown reports an error and match-unknown treats the bits as equal. An edit matching neither preview is other-edit.](images/review-choices.svg)

- For `KL-TB-001` with the same settings, exact matches to a single verified replacement are labeled `reject-unknown` or `match-unknown`.
- Changes to configuration, policy, setup files and other inputs are distinguished. Edits such as deleting the comparison, using a two-state type or disabling a condition do not match either preview and require review as `other-edit`.
- Both reports and workspaces must verify. The tool always returns `behaviorVerified: false`. Run relevant tests to check the intended behavior.

The [tests](../tests/test_review.py) cover exact previews, unrelated changes, policy-only changes and withheld suggestions. AI-generated repairs have yet to be evaluated on independent held-out cases.
