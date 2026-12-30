# Trials on pinned projects

[日本語](EVALUATION.ja.md) · [Development plan](PLAN.md) · [Rule notes](rules/README.md)

**Latest mixed-profile results.** At [`0dca157`](https://github.com/kurochan001/kirima-lint/tree/0dca1575f0fa0a41b7df1f870109d761c9678626) we ran two configurations of each project 12 times. All 48 analyses completed with `gate: fail` due to warnings. Finding identities were stable within each configuration. [Reproduction steps and measurements](#mixed-trials)

Measured on 2026-12-30 on macOS arm64 with a Release build and slang `9ab65473`. The trials checked analysis completion and counts. They did not run simulations or DPI, or adjudicate every finding.

## Initial trials using the `tb` profile

| Input | Top | Project | External UVM | Wall time | Peak RSS |
|---|---|---:|---:|---:|---:|
| [UVM template](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | `tb_top` | 1,438 | 1,153 | 0.30 s | 211 MiB |
| [DDR](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | `tb_ddr_mc` | 1,105 | 1,153 | 0.27 s | 200 MiB |

- Both analyses completed and returned 1 because of warnings. Counts include warnings and advice. The resource figures are single observations including JSON output. Unreviewed counts cannot establish precision.
- Use the first build in each revision's `tb/sim.toml` and the matching sources from `docs/strategy/blocks.toml`. Run `--profile tb --timescale 1ns/1ps --top <top> --format json` with the Accellera UVM 2020.3.2 src directory as both `-I` and `--external-dir`. Add the build's include paths in order and supply `uvm_pkg.sv`, RTL sources and the build's files in that order. Use no additional defines and separate compilation units.
- Without the default time scale DDR stopped with 39 `MissingTimeScale` errors. Both projects use the default above in their simulation setup. Local declarations take precedence.
- Specializations of a generic class can trigger both outcomes of `dynamic-cast-const` at a single site. Group by site and outcome and retain the messages in `originalDiagnostics`. Totals after grouping agreed across four successive runs. The set of type pairs reported by slang can vary, so changes in that set require review.
- Passing the randomization result to the template's checking function did not trigger a discard warning. Project-specific kirima-lint advice consisted of 1 and 7 `KL-TB-003` findings respectively. The intended padding remains unreviewed.

## DDR comparison constants

Run the same 14 design files alone with `--profile rtl --top ddr_mc --timescale 1ns/1ps --check KL-RTL-011`. Advice covered all 15 comparison sites in `mc_limits` identified in the [D6 record](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22). There were no other findings for this rule. Changing only these 15 constants from 7 to 8 bits in a temporary copy eliminated this advice. Both runs returned 1 with 128 other findings awaiting review.

## Combined RTL and testbench analysis

We used the same inputs, tops and timescales as above with `--profile mixed --rtl-dir rtl --tb-dir tb` and UVM under `--external-dir`. We enabled `KL-RTL-011`, both UVM and SVA checks and `KL-COV-001`. Both analyses completed with warnings and exit code 1.

| Project | Inputs (RTL / TB / external) | Findings (RTL / TB / external) | kirima-lint rules |
|---|---|---|---|
| Template | 15 / 60 / 170 | 32 / 1,406 / 1,147 | 1 TB `KL-TB-003` |
| DDR | 14 / 77 / 170 | 143 / 977 / 1,147 | 15 RTL `KL-RTL-011` and 7 TB `KL-TB-003` |

We checked the input roles and finding breakdown. All inputs were classified. Common checks ran on all files, while external files were excluded from profile-specific rules. The absence of a finding gives no measure of detection coverage. Individual findings still require review.

<a name="mixed-trials"></a>

## Repeating the mixed trials

The [evaluation tool](../tools/evaluate_projects.py) uses Python 3.12 or newer, `jsonschema==4.25.1`, Git and macOS or GNU `/usr/bin/time`. Supply local clones containing the revisions above and an unpacked copy of Accellera UVM 2020.3.2. The tool extracts pinned revisions into temporary directories independently of the working trees. It checks the paths and SHA-256 digests of 170 UVM inputs. It requires no network access or simulation.

```sh
python3 tools/evaluate_projects.py --cli build/kirima-lint --repeat 12 \
  --template ../kirimasim-uvm-template --ddr ../kirimasim-uvm-ddr \
  --uvm-src ../kirimasim-uvm-template/third_party/uvm/2020.3.2/src
```

For the repeat measurements we added `--format-control --policy-control` to the command above. Both controls run in temporary copies after timing. We measured the Release build at `0dca157` on 2026-12-30 on macOS arm64. Times are medians from CLI startup through JSON output. Peak RSS is the largest of 12 observations. Python validation is excluded. [Earlier measurements](https://github.com/kurochan001/kirima-lint/blob/0dca1575f0fa0a41b7df1f870109d761c9678626/docs/EVALUATION.md)

| Project | Completed | Median | Peak RSS | Changed finding identities |
|---|---|---|---|---|
| Template | 12 / 12 | 0.362 s | 224 MiB | 0 |
| DDR | 12 / 12 | 0.347 s | 213 MiB | 0 |

Previously, some external UVM `$cast` findings changed identity between identical runs. All identities agreed after [matching resolved class specializations](POLICY.md). The original message breakdown can still vary, so reports can differ byte for byte. All 15 target DDR sites were detected. Widening those literals in the temporary copy removed all findings for that rule. Other findings remain unadjudicated. Exit code 0 from the evaluation tool denotes successful reproduction. Each lint outcome remains in its own `gate` field.

## Matching formats to conditionals

Add `--format-control` to check the locations of `?` and `%s` for `KL-TB-003`, the byte lengths of both literals and the common packed width against the pinned sources. The tool then casts both branches explicitly to `string` in temporary copies and repeats the check with the same configuration.

Results agreed at `f4df0ce` and `0dca157`. One site shared by both projects counts once in each.

| Project | Advice with expected locations and widths | Of these, inside macro arguments | Same rule after casts |
|---|---|---|---|
| Template | 1 / 1 | 0 | 0 |
| DDR | 7 / 7 | 3 | 0 |

Three DDR results share one UVM macro expansion site. The [related locations](EDITOR.md) distinguish the individual arguments. Actual runtime output and the acceptability of padding remain unassessed. Other warnings keep both gates failing after the casts.

## Experimental checks

We added `--experimental` to the same command to enable `KL-RTL-012` (same-edge transfer), `KL-RTL-013` (partial asynchronous reset), `KL-RTL-014` (read after a conditional write) and `KL-UVM-003` (return before dropping an objection). Values are median elapsed time and peak RSS from 12 runs per configuration at `0dca157`.

| Project | Six selected checks | With four experiments | Added findings |
|---|---|---|---:|
| Template | 0.362 s, 224 MiB | 0.358 s, 224 MiB | 0 |
| DDR | 0.347 s, 213 MiB | 0.329 s, 213 MiB | 0 |

All 48 runs completed with `gate: fail` due to existing warnings. No finding identities changed within a configuration. Load and cache effects are included. With no new findings in the original projects, precision is undefined. Misses in these projects remain unknown.

- After timing, the evaluator adds [transfer](../tests/cases/transfer.sv), [reset](../tests/cases/reset.sv), [conditional write](../tests/cases/conditional.sv) and [real UVM](../tests/projects/objection.sv) probes in disposable copies and binds them under each project top. Each check identified its target token once per project. Switching to a nonblocking write, adding the reset assignment, assigning in both branches and dropping the objection on the early path left zero extra findings.
- An [independent matrix](../tests/test_paths.py) identified 8 of 64 transfer variants, 16 of 32 reset variants, 8 of 32 conditional write variants and 8 of 16 objection variants. All 40 expected matches were found, with no extra findings on 104 controls. All 144 were quiet by default. These labels describe the [bounded patterns](rules/README.md). Runtime failure has not been assessed.

## Baseline matching

Append `--policy-control` to export and match candidates in disposable copies. The trial checks that English and Japanese agree on candidates, inputs, finding locations, fingerprints and statuses, and that ambiguous findings stay new. No actual project approvals or waivers are made.

The mixed configuration above was measured on 2026-12-30 before and after [including declaration names](POLICY.md) in matching (`6877683` and `f6e0a74`). Every finding had a fingerprint. All occurrences of a repeated fingerprint stayed new.

| Project | Total | Unique matches | Ambiguous findings | New findings after change |
|---|---:|---:|---:|---|
| Template | 2,585 | 2,148 → 2,357 | 437 → 228 | 137 project, 91 external |
| DDR | 2,267 | 1,854 → 2,052 | 413 → 215 | 124 project, 91 external |

At `0dca157` both configurations reproduced the updated unique match and ambiguous group counts. Both trials retained new warnings and `gate: fail` even with every unique candidate marked known. The updated keys still had 75 and 70 ambiguous groups respectively. These counts measure matching only. Diagnostic accuracy and the number of underlying bugs remain unassessed.
