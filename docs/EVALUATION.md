# Trials on pinned projects

[日本語](EVALUATION.ja.md) · [Development plan](PLAN.md) · [Rule notes](rules/README.md)

<a name="guide-checks"></a>

## Reproducing the 206 reference examples

On 2027-01-02 we used the eighteen new checks on top of [`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23) with slang `9ab65473` to check the [illustrated guide](rules/guide/README.md). For each rule, save the example as a separate `demo.sv`, append `--format json` to the command on the page, then apply the displayed diff and repeat. [The file-order comparison](rules/guide/KL-TB-008.md) also uses three auxiliary files.

| Build | 206 triggering examples | 206 controls | CTest suites |
|---|---|---|---|
| `KL_WITH_TIDY=ON` | One finding each, 16 warnings and 190 advisories | All clean | 111 / 111 passed |
| `KL_WITH_TIDY=OFF` | One finding each, 16 warnings and 190 advisories | All clean | 111 / 111 passed |

All 824 static analyses completed. Rule IDs, locations, severities and exit codes matched the guide. Neither run selected individual slang-tidy checks. The severity counts describe these examples. Merging with an existing warning can affect severity for other inputs. These checks establish reproducibility of the examples and leave real-project precision unmeasured.

Both runs on macOS (arm64) used `KL_FULL_MATRIX=1` and the SARIF 2.1.0 schema. The regular build ran 722 tests. The build without slang-tidy instrumented both the CLI and slang with ASan and UBSan. Only `test_ff_temporary` requires slang-tidy and is skipped in this configuration.

### Evaluations of the 156 additional rules

The seventeen groups below extend the original 50 rules. Each linked trial retains its original revisions and measurement dates. See each section for the scope of its external trials.

After [building](../README.md#build-and-run), rerun the seventeen guide suites for the 156 additional rules. This command excludes the original 50 examples.

```sh
ctest --test-dir build -R '_guides$' --output-on-failure
```

| Evaluation inputs | Added rules | Scope and exclusions |
|---|---:|---|
| [Arrays, expressions, constraints and verification constructs](#suite-pitfalls) | 11 | [Detection criteria](rules/README.md#suite-pitfalls) |
| [UVM calls and predicates](#uvm-contracts) | 7 | [Detection criteria](rules/README.md#uvm-contracts) |
| [Assumptions and evaluation timing](#sva-formal) | 8 | [Detection criteria](rules/README.md#sva-formal) |
| [Code coverage and cover properties](#unr-coverage) | 9 | [Detection criteria](rules/README.md#unr-coverage) |
| [DDR mutations](#ddr) | 10 | [Detection criteria](rules/README.md#ddr) |
| [DMA, registers, accounting and DPI-C](#template) | 9 | [Detection criteria](rules/README.md#template) |
| [UVM configuration, responses, registers and recording](#kirima-uvm) | 12 | [Detection criteria](rules/README.md#kirima-uvm) |
| [Consecutive requests, sampling, test termination and AMS bridges](#series-verification) | 11 | [Detection criteria](rules/README.md#series-verification) |
| [Adder, same-edge races, files, timing and UVM](#verification) | 10 | [Detection criteria](rules/README.md#verification) |
| [Loops, processes, randomization, inactive assertions and coverage](#runtime) | 6 | [Detection criteria](rules/README.md#runtime) |
| [RISC-V SoC, interrupts and bus monitors](#soc) | 6 | [Detection criteria](rules/README.md#soc) |
| [Handbook faults and tool differences](#handbook) | 10 | [Detection criteria](rules/README.md#handbook) |
| [Values and ordering set by the language](#semantics) | 11 | [Detection criteria](rules/README.md#semantics) |
| [Test fixes and tool differences](#suite-findings) | 11 | [Detection criteria](rules/README.md#suite-findings) |
| [UVM library behavior from kirimasim-uvm-tests](#uvm-suite) | 7 | [Detection criteria](rules/README.md#uvm-suite) |
| [Patterns from kirimasim's verification and issues](#issues) | 15 | [Detection criteria](rules/README.md#issues) |
| [Comparisons decided by constants and X](#constant) | 3 | [Detection criteria](rules/README.md#constant) |

<a name="earlier-trials"></a>

## Initial project trials and RTL review

**[Review of 16 added RTL checks](#rtl-review)** found no change in the two original projects. The checks detected all 18 actionable sites in a separate design with documented intent, up from 16 before `017` and `020` were extended.

**Repeated mixed-profile measurements.** At [`0dca157`](https://github.com/kurochan001/kirima-lint/tree/0dca1575f0fa0a41b7df1f870109d761c9678626) we ran two configurations of each project 12 times. All 48 analyses completed with `gate: fail` due to warnings. Finding identities were stable within each configuration. [Reproduction steps and measurements](#mixed-trials)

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

<a name="rtl-review"></a>

## Reviewing 16 RTL checks against design intent

**Repeated on 2027-01-02.** Enabling `KL-RTL-015` through `030` left the findings unchanged in both original projects. In a separate [event recorder](../tests/projects/rtl_review.sv), all 18 actionable sites were detected. Four intentional exceptions also drew findings. The checks remain opt-in.

The first run on 2026-12-31 detected 16 sites and missed line 39 for `017` and line 66 for `020`. [Issue #2](https://github.com/kurochan001/kirima-lint/issues/2) added both patterns. The same recorder served to check that extension, so 18 of 18 says nothing about detection rates in unseen designs.

### Reproduce the comparison

The first run used [evaluation code at `4b1b54b`](https://github.com/kurochan001/kirima-lint/tree/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b) and the [CLI at `a4c59d5`](https://github.com/kurochan001/kirima-lint/tree/a4c59d531dd44dd0419b1f899ab05fce4591b2d8). The CLI sources are identical at both revisions. The repeat used the same evaluation code and recorder with the CLI at [`7903eb6`](https://github.com/kurochan001/kirima-lint/tree/7903eb621bcca0aedb0351912924d23bafd20a8c), which includes the changes for Issue #2 ([`73f3689`](https://github.com/kurochan001/kirima-lint/commit/73f3689966fe4e88b3cdffdbb14f35d7d6592d0e)). Without those changes, [`0834ce2`](https://github.com/kurochan001/kirima-lint/tree/0834ce2171f06f07fe459e18e5d08f26ead3d013) reproduced the original 16 hits and two misses. Both were Release builds on macOS arm64 with slang `9ab65473` and slang-tidy linked. Use the [mixed-trial prerequisites](#mixed-trials).

```sh
python3 tools/evaluate_projects.py --cli build/kirima-lint --repeat 1 --rtl-review \
  --template ../kirimasim-uvm-template --ddr ../kirimasim-uvm-ddr \
  --uvm-src ../kirimasim-uvm-template/third_party/uvm/2020.3.2/src > rtl-review.json
```

1. **Original projects.** Add the 16 rules to the six selected checks, verifying that inputs and setup files match. The JSON field `rtlReview.comparison.byRule` records counts before and after, additions and removals. The `changedSites` list covers all rules by location, severity and scope, including moves with unchanged totals and replaced warnings.
2. **Independent cases.** Bind the recorder under each top in its disposable copy. In `rtlReview.probe`, `byRule` gives line numbers by outcome, `totals` counts the outcomes and `untested` lists rules without an actionable case. The evaluator checks the rule, instance, severity and exact start and end byte positions of the token. Duplicates and unexpected locations fail evaluation.
3. **Provenance.** Each result includes the project `revision`, `tool` metadata and hashes for the CLI, UVM inputs, fixture and configurations. The `--repeat` option controls the baseline run count. The additional comparison and bound run each execute once outside the timings. Exit 0 from the tool means the evaluation completed.

| Original project | Baseline | With 16 checks | Added or removed sites | Both gates |
|---|---:|---:|---:|---|
| [Template `acbef59`](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | 2,585 | 2,585 | 0 | Failed on existing warnings |
| [DDR `d4a2cf4`](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | 2,267 | 2,267 | 0 | Failed on existing warnings |

### 38 labelled sites in the recorder

Links give line numbers in the [pinned fixture](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv). The same cases produced identical results under both tops and count once. All 16 rules had actionable cases. No control triggered its target rule. Precision and misses in the original projects remain unknown for all 16 rules.

![All 18 actionable sites were flagged. All four intentional exceptions were flagged. The 16 controls stayed quiet.](images/rtl-review-sites.svg)

| Rule | Design concern | Actionable hit | Intentional hit | Miss | Quiet control |
|---|---|---:|---:|---:|---:|
| `KL-RTL-015` | Enable may change mid-cycle | [19](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L19) | — | — | [20](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L20) |
| `KL-RTL-016` | Reset event on release | [24](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L24) | — | — | [26](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L26) |
| `KL-RTL-017` | Direct ADC word transfer | [35](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L35), [39](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L39) | [36](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L36) | — | [37](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L37) |
| `KL-RTL-018` | Swapped alarm inputs | [45](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L45) | [46](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L46) | — | [47](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L47) |
| `KL-RTL-019` | Independent copies of one trigger | [64](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L64) | — | — | [67](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L67) |
| `KL-RTL-020` | Mutually exclusive states join | [65](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L65), [66](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L66) | — | — | [68](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L68) |
| `KL-RTL-021` | First stage drives IRQ and wake | [73](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L73) | — | — | [58](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L58) |
| `KL-RTL-022` | Mask between stages | [84](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L84) | — | — | [85](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L85) |
| `KL-RTL-023` | Opposite edge when a full cycle is required | [88](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L88) | — | — | [90](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L90) |
| `KL-RTL-024` | Decode immediately before crossing | [95](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L95) | — | — | [98](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L98) |
| `KL-RTL-025` | Stop request overwritten | [107](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L107) | — | — | [111](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L111) |
| `KL-RTL-026` | Data loaded on reset | [119](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L119) | [121](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L121) | — | [123](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L123) |
| `KL-RTL-027` | Emergency input omitted from sensitivity list | [127](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L127) | — | — | [128](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L128) |
| `KL-RTL-028` | Bitwise inversion for an all-zero test | [130](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L130) | — | — | [131](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L131) |
| `KL-RTL-029` | Logical equality to detect high impedance | [137](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L137) | — | — | [138](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L138) |
| `KL-RTL-030` | Two-bit selector for eight channels | [143](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L143) | [144](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L144) | — | [145](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L145) |
| **Total** | **38 sites** | **18** | **4** | **0** | **16** |

### Decisions and recommendations

- **Clock relationships.** Acquisition clock `adc_clk` and host clock `bus_clk` have no guaranteed phase relationship. The `torn` transfer lacks a protocol holding the word stable and needs review. The clock `local_clk` is a direct alias of `adc_clk`. The `017` finding on `mirror` is an intentional exception.
- **Other exceptions.** The spare connector deliberately crosses its inputs (`018`). Named connections would make that clear. Boot mode samples a board strap specified to remain stable through reset (`026`), while `busy` needs a fixed reset value. The service port exposes only the first four channels (`030`). Disabling these rules globally would hide actionable findings in the same circuit.
- **Earlier misses.** Rule `017` now covers the word and valid flag updated in one block on line 39. Rule `020` covers the join after masking one synchronized operand on line 66. The same-clock transfer on line 37 and the single synchronized outputs combined with local signals on lines 67 and 68 stay quiet.
- **Remaining limits.** The rules skip conditional captures, transfers overwritten by a later statement, joins with masks on both sides, masks of two or more levels and joins through intermediate nets. Review these patterns manually. The guides for [017](rules/guide/KL-RTL-017.md) and [020](rules/guide/KL-RTL-020.md) list the conditions and intentional exceptions.

This static exercise uses original cases. It cannot establish field precision, physical timing or CDC safety. Keep the rules opt-in. See the [scoring code](../tools/rtl_review.py), [regression tests](../tests/test_rtl_review.py) and [rule boundaries and standard clauses](rules/README.md#rtl-quality).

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

<a name="suite-pitfalls"></a>

## Eleven optional checks on kirimasim-tests

On 2026-12-31 we compared `9cd1bb3` with the version adding the [eleven checks](rules/README.md#suite-pitfalls) on Linux. We linted individual files from a [pinned kirimasim-tests revision](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests) separately from the two projects above.

Select the immediate `.sv` children of `tests/ch7`, `ch9`, `ch11`, `ch16`, `ch18`, `ch19`, `ch20` and `ch40` containing `:type: simulation` and excluding `:should_fail_because:`. Run `--profile tb` on all 2,040 files and also `--profile rtl` on the 936 files in chapters 7 and 11. Run in each file's directory with `--format json` and add `-I class_handle_equality` for names containing `class_handle_equality_`.

- **Default checks** matched across all 2,976 runs on exit status and each finding's ID, line, severity and fingerprint. Exit codes were 0 in 2,153 runs, 1 in 817 and 2 in six.
- **Six incomplete analyses** involved four chapter 20 elaboration tests using `$error` or `$fatal` and one case each of `AlwaysWithoutTimingControl` and `InvalidEventExpression` in chapter 9.
- **Replacing the profile option with the [TB](../examples/tb-pitfalls.toml) or [RTL](../examples/rtl-pitfalls.toml) configuration** preserved all exit codes and produced 11 findings under new IDs in eight files. Counts were four for `KL-RTL-031`, one for `KL-RTL-032`, three for `KL-TB-012`, two for `KL-RAND-003` and one for `KL-RAND-004`. The counts include merged warnings and deliberate test constructs. They cannot establish the number of defects.

For five files we also checked revisions before test fixes. Counts below include only the indicated rule. Both the pass and fail calls for `assert final` occur on the same line.

| Issue | Rule | Earlier source | Pinned source | Findings |
|---|---|---|---|---|
| [#45](https://github.com/kurochan001/kirimasim-tests/issues/45) | `KL-COV-002` | [test_cg_transition_syntax_all_forms.sv](https://github.com/kurochan001/kirimasim-tests/blob/c9b2b5af7866ca2a9fdef9a60561b6ddaf09a0ce/tests/ch19/test_cg_transition_syntax_all_forms.sv#L31) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch19/test_cg_transition_syntax_all_forms.sv) | 1 → 0 |
| [#120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` | [test_process_random_state.sv](https://github.com/kurochan001/kirimasim-tests/blob/240091193208c0bbe5d44ea88bb5fd129d061d12/tests/ch9/test_process_random_state.sv#L32) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_process_random_state.sv) | 1 → 0 |
| [#120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` | [test_process_self_status_kill.sv](https://github.com/kurochan001/kirimasim-tests/blob/240091193208c0bbe5d44ea88bb5fd129d061d12/tests/ch9/test_process_self_status_kill.sv#L34) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_process_self_status_kill.sv) | 1 → 0 |
| [#165](https://github.com/kurochan001/kirimasim-tests/issues/165) | `KL-SVA-004` | [test_deferred_assertion_flush.sv](https://github.com/kurochan001/kirimasim-tests/blob/6a8100fdf499f8b5441535460c67f4edb0ff0054/tests/ch16/test_deferred_assertion_flush.sv#L58) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch16/test_deferred_assertion_flush.sv) | 2 → 0 |
| [#176](https://github.com/kurochan001/kirimasim-tests/issues/176) | `KL-COV-003` | [test_coverage_save_merge.sv](https://github.com/kurochan001/kirimasim-tests/blob/6a8100fdf499f8b5441535460c67f4edb0ff0054/tests/ch40/test_coverage_save_merge.sv#L42) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch40/test_coverage_save_merge.sv) | 1 → 0 |

<a name="uvm-contracts"></a>

## Seven rules from kirimasim-uvm-tests

### Nightly results and rule selection

We joined the [December 31, 2026 Nightly](https://github.com/kurochan001/kirimasim-uvm-tests/actions/runs/52853362310) records by test name. The [2,829 tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a1cd91d58c28a294c1d915afba10342993de9413/tests) ran with kirimasim 0.7.5 (`6a1240968549`) on [Accellera UVM 2020.3.2](https://github.com/kurochan001/kirimasim-uvm-tests/blob/4cd1bae742f2bff259d9475be61ac3ba2f4531a9/latest/kirimasim.json) and the [Kirima UVM fix build](https://github.com/kurochan001/kirimasim-uvm-tests/blob/4cd1bae742f2bff259d9475be61ac3ba2f4531a9/latest/kirimasim@2020.3.2-kirima-1-fix.json). All 2,376 matches on Accellera also matched on Kirima UVM, as did 336 of the 392 failures. Both runs had 56 failures in common and 61 unsupported cases. We used the published simulation results and performed static analysis locally.

A negative test passes when the expected rejection occurs. The [combined-operation case](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u05/test_field_op_rejects_combined_pack_unpack_flags.sv#L39) failed with Accellera and passed with the fix build. Both sources contain the same call. The [optional rules](rules/README.md#uvm-contracts) distinguish that call from the [library condition](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/docs/uvm-findings.md) that checks it.

### Local lint measurements

A text search of all 2,829 tests selected 293 files containing relevant API names or keys. We linted them against both libraries. Each column counts unique sites by rule, file, line and column. Repeating a library finding across batches counts once.

| Rule | Accellera | Kirima fix | Example |
|---|---:|---:|---|
| `KL-UVM-004` | 2 | 2 | [Pack and unpack together](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u05/test_field_op_rejects_combined_pack_unpack_flags.sv#L39) |
| `KL-UVM-005` | 3 | 3 | [65 bits requested for a 64-bit input](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u16/test_packer_integral_size_65_reports_error_before_independent_boundary_control.sv#L60) |
| `KL-UVM-006` | 4 | 4 | [Null item](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u14/test_sequence_start_item_null_argument_reports_error_and_returns.sv#L64) |
| `KL-UVM-007` | 2 | 2 | [Ordinary object as a default sequence](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u15/test_default_sequence_rejects_object_wrapper_with_required_error.sv#L94) |
| `KL-UVM-008` | 6 | 6 | [Connection from a target](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u12/test_tlm2_blocking_target_socket_connect_reports_error_for_each_forbidden_call.sv#L53) |
| `KL-UVM-009` | 1 | 0 | [Direct construction of a virtual class](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uE/test_builtin_dispatcher_virtual_class_rejects_direct_construction.sv#L31) |
| `KL-TB-013` | 1 | 0 | `uvm_field_op.svh:73` · `flag_check & !$onehot(flag_check)` |

- Accellera had 18 test sites across 15 files plus one library site. Kirima UVM had 17 test sites across 14 files. Of the 15 files flagged with Accellera, 11 went from failure to match, three matched on both and one failed on both. A count of findings cannot determine the number of defects.
- Each library completed analysis on 292 files. With Accellera, the [enum unpack macro](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uB/test_unpack_macro_enum_interoperates_with_an_independent_scalar_api.sv) triggered `slang/NotEnoughMacroArgs`. With Kirima UVM, the negative construction test triggered `slang/NewVirtualClass` without a redundant `KL-UVM-009`.
- The 64-bit path is inactive in four macro tests including [97-bit packing](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uB/test_pack_macro_intn_97_interoperates_with_an_independent_scalar_api.sv#L38). Neither library produced `KL-UVM-005` on the inactive path.
- We also ran 21 representative files individually with each library using the default `--profile tb`. All 42 runs matched `fa5c290` on exit code, ID, file, line, severity and fingerprint, including existing warnings and the expected rejection.

### Reproduction

Use a sibling [checkout of the pinned suite](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a1cd91d58c28a294c1d915afba10342993de9413). Follow its [library setup](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/docs/testing.md) with both `third_party/uvm.lock` and `third_party/kirima-uvm-fix.lock`. After building kirima-lint, run this from its root.

```sh
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --jobs 4 > uvm-evaluation.json
```

The [offline script](../tools/evaluate_uvm.py) loads `:files:` dependencies first, uses the [sample configuration](../examples/uvm-contracts.toml) with `UVM_NO_DPI` and adds `KIRIMA_UVM_FIX_ALL` for the fix build. It groups up to 24 files and splits incomplete batches. To lint each test separately, add `--batch-size 1`.

<a name="sva-formal"></a>

## Eight SVA checks from kirimasim-formal-tests

On 2026-12-31 we evaluated the [eight checks](rules/README.md#sva-formal) on Linux using 211 inputs from the [pinned suite](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/README.md). This run used lint and the suite's Python reference models. The formal results come from the [December 30 CI run](https://github.com/kurochan001/kirimasim-formal-tests/actions/runs/52661721217) and the published experiments below.

### Constraints that prevent a check from firing

In the [FIFO and bus reachability experiment](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/docs/vacuity.md), 47 of 48 antecedents and all 40 covers were reachable across five normal configurations. With reset held, only the five reset antecedents could trigger.

| Inputs | Lint results | Interpretation |
|---|---|---|
| Five normal configurations | No findings from these eight checks | `ap_shift` in the one-entry FIFO needs a second item. Establishing that it never fires requires reasoning about state. |
| Five configurations with `HOLD_RESET` | `005` identified 43/43 unreachable antecedents and `006` identified 33/40 unreachable covers | The remaining targets depend on state. They were `cp_flush` twice, `cp_reset_half` and `cp_reset_both` twice each, and `cp_reset_two` once. |
| [Five IRQ configurations](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/rtl/irq.sv) | Normal and priority-bug cases had no findings. `irq_masked` flagged `cp_both`, `irq_locked` flagged three antecedents and `cp_both`, and `irq_conflict` flagged `ap_reset` and `as_initial_reset` | The initial conflict in `007` depends on `at_start` retaining its initial value. The priority bug itself is outside scope. |

### Sample timing and cancellation

The [49 property forms](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/docs/properties.md) combine two disable modes with two waveforms, yielding 196 designs. Each has four lanes of assertions and covers. The published run on two backends checked 392 verdicts, 2,152 witnesses and 196 replay pairs.

| Check | Design/label pairs flagged | Focus |
|---|---:|---|
| `KL-SVA-008` | 16 | Extra delay after nonoverlapped implication |
| `KL-SVA-009` | 48 | Antecedents with delay ranges, unbounded delays or repetitions |
| `KL-SVA-010` | 16 | Reading the antecedent endpoint at the next sample |
| `KL-SVA-011` | 16 | Sequence `and` with different endpoints |
| `KL-SVA-012` | 96 | Review later cancellation on [fork `38d1670` with svlang `6c25f24`](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/versions.json) |

The [model comparison](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/disable_check.py) found 133 differences in first observations per label across 42 designs. It classified 93 as late, 30 as beyond the bound and 10 as lost to cancellation after a decision. The 96 candidates for `012` included all ten lost observations (seven assertion failures and three cover hits). Candidate counts do not measure actual failures. Across all 98 waveform pairs the IDs and labels stayed identical. Both `009` and `012` can flag one expression for independent reasons.

### Reproduce the lint measurements

Run from the kirima-lint root after building. The [evaluation script](../tools/evaluate_sva.py) imports Python modules from the supplied checkout, so use a trusted copy. Normal lint and regression tests have no dependency on the external suite.

```sh
git clone https://github.com/kurochan001/kirimasim-formal-tests.git ../kirimasim-formal-tests
git -C ../kirimasim-formal-tests checkout --detach 14987a167941d1b66811197118e42b8b0d68e666
python3 tools/evaluate_sva.py ../kirimasim-formal-tests --binary build/kirima-lint
```

Add `--previous /path/to/kirima-lint` to compare the exit code and JSON `findings` with an earlier binary under `--profile tb`. All 211 inputs matched [`18436ae`](https://github.com/kurochan001/kirima-lint/commit/18436aea2f84b2bbafdcae30ef3d066c6c26e156).

<a name="unr-coverage"></a>

## Nine coverage checks from kirimasim-unr

On 2026-12-31 we ran the [nine checks](rules/README.md#unr-coverage) on Linux using all 33 SystemVerilog files in the [pinned checkout](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/README.md). We ran lint locally. Simulation, witness and proof results come from the linked upstream records.

We checked 20 standalone designs and 19 design/testbench combinations under both the [RTL](../examples/rtl-unr.toml) and [TB](../examples/tb-unr.toml) configurations. All 78 analyses completed. The 47 advisories represent 22 distinct combinations of rule ID, file, line and column. These counts do not establish defects or prove unreachability.

| Check | Sites | Comparison |
|---|---:|---|
| `KL-RTL-033` | 5 | The `default` arms in the [four X/Z fixtures](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u2b/README.md) and [command_unit](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-l1/command_unit.sv). In the four fixtures, `c_flag` can hit in four-state simulation despite a two-state proof of unreachability. |
| `KL-RTL-034` | 1 | In [ring](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-u4/ring.sv), the item for state 2 fixes `q[0]` at 0. The true arm for the direct 2 → 1 transition cannot fire here. |
| `KL-RTL-035` | 2 | [fsm_seen](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-u3/README.md) has no return update for `seen10_fall` and `seen11_fall`. Explaining `seen11_rise` requires separate state analysis. |
| `KL-RTL-036` | 1 | The `pulse` in [C02](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u4a/c02/toggles.sv). The zero count for `r` in the same run involved X changing to 1, outside this pattern. |
| `KL-RTL-037` | 2 | The `st == 3` test in [C01](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u3a/c01/c01.sv) and the state 3 item in ring. Both initializers and all updates lie in the set 0, 1, 2. |
| `KL-RTL-038` | 1 | The [counter](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/user-guide.ja.md) guard `c > 9`. The `c == 9` arm missed in six cycles and hit in twenty. It received no advice. |
| `KL-COV-004` | 1 | The bit test contradicts the required source state in `cp_arc_21` in ring. The check skips `cp_arc_20`. |
| `KL-COV-005` | 2 | Both `cu_line_l26_default` and `cu_fsm_arc_default_idle` in [L1](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-l1/README.md) exclude all two-bit encodings. |
| `KL-COV-006` | 7 | Four later labels in command_unit, one in each of two constrained guarded_unit variants, and the `cp_rhs_true` / `cp_arc_12` pair in ring. |

In the [December 30 comparison](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/notes/check-cov-2026-12-30.ja.md), bounded search alone left `cp_arc_21` and `cp_state_3` inconclusive. The project separately checked certificates for both. Lint identifies a contradiction in the first cover and a missing state update in the RTL for the second. An expression and an FSM transition can represent distinct goals even when they share a predicate. `006` asks for a mapping review. No counts or exclusions are transferred.

### Reproduce the coverage measurements

Run from the kirima-lint root after building. The [evaluation script](../tools/evaluate_unr.py) reads local source files and requires no simulator or formal engine.

```sh
git clone https://github.com/kurochan001/kirimasim-unr.git ../kirimasim-unr
git -C ../kirimasim-unr checkout --detach d95fb60fd18ae2ff03676f9306e84eb4b640ac60
python3 tools/evaluate_unr.py ../kirimasim-unr --binary build/kirima-lint
```

Add `--previous /path/to/kirima-lint` to compare exit codes and JSON `findings` under the same default settings. All 78 comparisons matched [`2570e47`](https://github.com/kurochan001/kirima-lint/commit/2570e47be8a577f4d105b96cb49b11099a6a962a). The script also compares exit codes and existing findings before and after enabling the new checks. Only this second comparison omits the configuration-dependent `fingerprint`.

<a name="ddr"></a>

## Ten checks from DDR mutation tests

[Rule conditions](rules/README.md#ddr) · [Evaluation script](../tools/evaluate_ddr.py) · [DDR revision 7ebb1c9](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/7ebb1c962f49276fe19670221043f298e0581467)

**The unmodified design produced no findings from the ten new checks.** Applying each SystemVerilog mutation separately triggered the new checks on 21 of 239 patches. All 22 locations fall on changed lines after patching. The last-beat mask mutation changes two expressions on one line. Three C driver patches were outside the scope of the trial.

The counts describe only the ten new checks. They measure neither defects in the original design nor simulation mutation coverage. Cases such as `bank_trcd_early` still need checks on actual command spacing. The DDR project [recorded 107 passing simulations with kirimasim 0.7.5](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/kirimasim-0.7.5.md). We ran static analysis here.

| Rule | Mutations | Sites | Patches |
|---|---:|---:|---|
| [`KL-RTL-039`](rules/guide/KL-RTL-039.md) | 1 | 1 | [`sched_row_top_bit`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/sched_row_top_bit.patch) |
| [`KL-RTL-040`](rules/guide/KL-RTL-040.md) | 1 | 1 | [`map_bits_swapped`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/map_bits_swapped.patch) |
| [`KL-RTL-041`](rules/guide/KL-RTL-041.md) | 2 | 2 | [`regs_clear_wins`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/regs_clear_wins.patch), [`regs_idle_clear_wins`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/regs_idle_clear_wins.patch) |
| [`KL-RTL-042`](rules/guide/KL-RTL-042.md) | 3 | 3 | [`stats_clear_partial`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_clear_partial.patch), [`stats_count_beats_clear`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_count_beats_clear.patch), [`stats_reset_one`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_reset_one.patch) |
| [`KL-RTL-043`](rules/guide/KL-RTL-043.md) | 1 | 1 | [`axi_wready_early`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/axi_wready_early.patch) |
| [`KL-RTL-044`](rules/guide/KL-RTL-044.md) | 1 | 2 | [`axi_last_mask_lost`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/axi_last_mask_lost.patch) |
| [`KL-TB-014`](rules/guide/KL-TB-014.md) | 3 | 3 | [`dfi_mon_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dfi_mon_real_time.patch), [`phy_time_from_ns`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/phy_time_from_ns.patch), [`pin_mon_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/pin_mon_real_time.patch) |
| [`KL-TB-015`](rules/guide/KL-TB-015.md) | 1 | 1 | [`dram_time_from_ns`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dram_time_from_ns.patch) |
| [`KL-TB-016`](rules/guide/KL-TB-016.md) | 1 | 1 | [`phy_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/phy_real_time.patch) |
| [`KL-TB-017`](rules/guide/KL-TB-017.md) | 7 | 7 | [`ddr_rules_paying_refresh`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_paying_refresh.patch), [`ddr_rules_reset_pulse`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_reset_pulse.patch), [`ddr_rules_retired_never`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_retired_never.patch), [`dfi_mon_no_width`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dfi_mon_no_width.patch), [`pin_mon_reset_edge`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/pin_mon_reset_edge.patch), [`scb_pass_open`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/scb_pass_open.patch), [`sw_interval_rounded`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/sw_interval_rounded.patch) |

### Reading the findings against the specification

- In the [D6 plan](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d6.md), MAP-01 covers the omitted row bit and swapped address bits. AXI-03 covers the lost last-beat mask. [Sections 2.3#7 and #11](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L121-L125) allow a write with no active lanes and require WREADY low until the corresponding address has been accepted. The idle requirement is specific to this DUT.
- The [D5 results](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d5-bench.md) show that `t_irq` and `t_events` missed `regs_clear_wins` and report timing-dependent detections with `t_refused` and `t_random`. [Section 4.1#7](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L187) preserves a simultaneous event on a write-one-to-clear flag. [Section 5.10#9](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L453) clears a counter even when an increment coincides. A single priority convention would break one of these requirements.
- The [D4 model](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d4-model.md) and [monitor tests](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d4-rules.md) document late-run timing errors when using real nanoseconds. These binary64 examples show a half-ps error before conversion to an integer and a pair of timestamps one ps apart that become indistinguishable.

```python
t = 4500000000000021
assert t / 1000.0 * 1000.0 - t == 0.5
assert 9000000000000001 / 1000.0 == 9000000000000002 / 1000.0
```

### Reproduce the DDR trial

Use Python 3.12 and Git from the repository root after building. Use fresh paths for the two input checkouts.

```sh
git clone https://github.com/kurochan001/kirimasim-uvm-ddr.git ../kirimasim-uvm-ddr
git -C ../kirimasim-uvm-ddr checkout --detach 7ebb1c962f49276fe19670221043f298e0581467
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py)
python3 tools/evaluate_ddr.py --binary build/kirima-lint --jobs 4 \
  --ddr ../kirimasim-uvm-ddr \
  --uvm ../kirimasim-uvm-tests/third_party/uvm/2020.3.2/src
```

The script stages the [RTL](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/strategy/blocks.toml) and [testbench](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/tb/sim.toml) configuration in a temporary directory and analyzes `tb_ddr_mc` under `mixed` with `1ns/1ps`. Including headers, the run read 14 RTL, 77 TB and 170 external UVM files. Repeat `--only sched_row_top_bit` with different patch stems to select cases. The `sites` object records paths, lines and columns after patching and whether each location falls on a changed line.

Add `--previous /path/to/kirima-lint` to compare default results on the original design. The new build matched [96a67ba](https://github.com/kurochan001/kirima-lint/commit/96a67ba8b0b7f1d49d6a0786474dd2d1cb6503aa) on exit code 1, 1,105 project findings and 1,147 external findings. For external `slang/dynamic-cast-const` alone, the comparison omits `originalDiagnostics` because even repeated runs of the old binary attached different UVM type specializations. The location, severity and `fingerprint` remain in the comparison.

<a name="template"></a>

## Nine checks from the UVM template

[Rule conditions](rules/README.md#template) · [Evaluation script](../tools/evaluate_template.py) · [Template revision 55ec4bf](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820)

**Each of five original builds produced just one new finding, the APB default bin.** The six new RTL checks flagged six mutations. Including the existing `KL-RTL-041` and extended `KL-RTL-042` brought the total to eight of 40 mutations at nine locations. After removing the baseline bin advice, all nine sites landed on changed lines.

### What the early tests missed

- In the [M2 trial](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m2-trials.md#L36-L56), all base addresses were multiples of 64 KiB, hiding a substitution of OR for addition. Moving the bases by one entry exposed the difference. `KL-RTL-046` identifies the overlapping bit positions without needing that stimulus.
- The [M8 record](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m8-regression.md#L93-L103) reports that `t_stat_wrap` followed the high bits of the statistics counters through to PRDATA and passed with 30 seeds. Checks `KL-RTL-048` and `049` detect two ways to lose those bits. The [register definitions](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/vplan/spec.txt#L181-L183) specify 32 bits for each field.

### RTL mutations on the two-queue build

| Rule | Patch | File after patching | Line:column | Change |
|---|---|---|---|---|
| [`KL-RTL-041`](rules/guide/KL-RTL-041.md) | [`regs_write_wins`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_write_wins.patch) | `rtl/regs/cmd_dma_regs.sv` | `282:11` | Existing |
| [`KL-RTL-042`](rules/guide/KL-RTL-042.md) | [`top_stat_clear_counts`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_stat_clear_counts.patch) | `rtl/cmd_dma_stat.sv` | `26:19` | Extended |
| [`KL-RTL-045`](rules/guide/KL-RTL-045.md) | [`wr_full_strobe`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/wr_full_strobe.patch) | `rtl/cmd_dma_wr.sv` | `119:24` | New |
| [`KL-RTL-046`](rules/guide/KL-RTL-046.md) | [`fetch_address_or`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/fetch_address_or.patch) | `rtl/cmd_dma_fetch.sv` | `63:47` | New |
| [`KL-RTL-047`](rules/guide/KL-RTL-047.md) | [`top_end_of_memory`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_end_of_memory.patch) | `rtl/cmd_dma_check.sv` | `28:47, 28:94` | New |
| [`KL-RTL-048`](rules/guide/KL-RTL-048.md) | [`regs_stat_cpl_cut`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_stat_cpl_cut.patch) | `rtl/regs/cmd_dma_regs.sv` | `237:57` | New |
| [`KL-RTL-049`](rules/guide/KL-RTL-049.md) | [`top_stat_cycles_cut`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_stat_cycles_cut.patch) | `rtl/cmd_dma_top.sv` | `100:88` | New |
| [`KL-RTL-050`](rules/guide/KL-RTL-050.md) | [`regs_clear_all`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_clear_all.patch) | `rtl/regs/cmd_dma_regs.sv` | `283:43` | New |

`top_end_of_memory` changes both source and destination comparisons on one line. Check whether the final byte fits under [section 5.4.3#6](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/vplan/spec.txt#L288). `KL-RTL-042` now accepts updates such as `if (enable) count <= count + 1;`. The evaluation includes `KL-RTL-041` and `042` separately. The [RTL example](../examples/rtl-template.toml) selects only the six new checks.

The [M8 dynamic tests](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m8-regression.md#L95-L103) detected all 40 mutations. The other 32 cases in this static trial include changes in ordering and timing. Functional correctness still needs independent verification.

### Coverage and DPI-C

- `KL-COV-007` points to [others in cp_strb](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/tb/agents/apb/apb_coverage.svh#L14-L17). [Issue #8](https://github.com/kurochan001/kirimasim-uvm-template/issues/8) reports a smoke result of 411 hits with a denominator of 721 that should be 720. Keep the bin for observation and check how the report accounts for it. `KL-COV-008` covers zero-weight items mentioned in the same issue. The original builds had none, so we used [isolated coverpoint and cross tests](../tests/test_template_coverage.py).
- In the [three G1 probes](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m0-probes/dpi_arrays), `KL-TB-018` flagged only line 8 of `gap_slice.sv`. A whole dynamic array and a whole queue passed without advice. This check targets [pinned release 0.7.4](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/kirimasim-0.7.4.md). We omitted a general warning for G25, including random variables wider than 64 bits, because [the simulator project reported support](https://github.com/kurochan001/kirimasim/issues/349#issuecomment-8237951529).

### Reproduce the template trial

Use Python 3.12 and Git. Use fresh paths for both input checkouts and run from the kirima-lint repository root after building.

```sh
git clone https://github.com/kurochan001/kirimasim-uvm-template.git ../kirimasim-uvm-template
git -C ../kirimasim-uvm-template checkout --detach 55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py)
python3 tools/evaluate_template.py --binary build/kirima-lint --jobs 4 \
  --template ../kirimasim-uvm-template \
  --uvm ../kirimasim-uvm-tests/third_party/uvm/2020.3.2/src
```

We used `cmd_dma` (two queues), one, three, four and the DUT default from the [build manifest](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/tb/sim.toml) under `mixed`, `tb_top` and `1ns/1ps`. Each build read 15 RTL, 60 TB and 170 external UVM files. Each worker applies a single patch in a temporary directory and restores the original file after analysis. We did not rerun simulation or formal verification.

Add `--previous /path/to/kirima-lint` to compare the five default builds. Each matched [8d6db5f](https://github.com/kurochan001/kirima-lint/commit/8d6db5f8da6b01d531a7d3fecfdee2312e2562e1) with exit code 1, 1,438 project findings and 1,147 external findings. As in the [DDR comparison](#ddr), only `originalDiagnostics` on external `slang/dynamic-cast-const` findings are omitted from this comparison.

<a name="kirima-uvm"></a>

## Twelve checks from Kirima UVM verification

[Rules and evidence](rules/README.md#kirima-uvm) · [Configuration](../examples/tb-kirima-uvm.toml) · [Evaluation script](../tools/evaluate_uvm.py)

**Upstream simulation.** [Kirima UVM reports](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/docs/fix-build.md) 2,314 matches with Accellera and 2,620 in fix mode across 2,829 tests on 2026-12-25 with kirimasim 0.7.0, macOS arm64 and `UVM_NO_DPI`. We selected cases where the caller's values or ordering expose a portability risk. For example, [the pattern `a+b`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-plus.md) can match `aXb` in one configuration and miss it in another.

**Static analysis here.** With each library, the checks identified 31 sites in 11 files under [kirima-uvm checks](https://github.com/kurochan001/kirima-uvm/tree/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks) and 31 sites in 22 files in [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/tests). The rule IDs and locations agreed across libraries. All twelve checks triggered in real code. We did not rerun the simulations.

| Input | Complete with Accellera 2020.3.2 | Complete with [Kirima v2020.3.2-1](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/third_party/kirima-uvm-fix.lock) in fix mode |
|---|---:|---:|
| `checks/*.sv` without control-specific macros | 84 / 95 | 95 / 95 |
| Incomplete controls with an upstream alternative for Accellera | 9 / 9, no additional sites | N/A |
| Candidate files selected by name from 2,829 tests | 311 / 311 | 311 / 311 |

In total 93 controls compiled with Accellera. The two remaining controls, [core_service_controls.sv](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/core_service_controls.sv) and [printed_names_controls.sv](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/printed_names_controls.sv), explicitly expect rejection by the official release. Incomplete runs do not count as clean.

| Rule | Control sites | Sites in 311 candidates | Example |
|---|---:|---:|---|
| [`KL-UVM-010`](rules/guide/KL-UVM-010.md) | 12 | 1 | [`config_field_controls.sv:34`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/config_field_controls.sv#L34) |
| [`KL-UVM-011`](rules/guide/KL-UVM-011.md) | 2 | 2 | [`glob_literal_controls.sv:47`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob_literal_controls.sv#L47) |
| [`KL-UVM-012`](rules/guide/KL-UVM-012.md) | 0 | 8 | [`test_is_match_plus_requires_at_least_one_character.sv:32`](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/tests/uF/test_is_match_plus_requires_at_least_one_character.sv#L32) |
| [`KL-UVM-013`](rules/guide/KL-UVM-013.md) | 1 | 13 | [`base_policy_controls.sv:150`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/base_policy_controls.sv#L150) |
| [`KL-UVM-014`](rules/guide/KL-UVM-014.md) | 1 | 3 | [`response_queue_controls.sv:76`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response_queue_controls.sv#L76) |
| [`KL-UVM-015`](rules/guide/KL-UVM-015.md) | 1 | 1 | [`response_queue_controls.sv:93`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response_queue_controls.sv#L93) |
| [`KL-UVM-016`](rules/guide/KL-UVM-016.md) | 2 | 0 | [`frontdoor_clear_controls.sv:70`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/frontdoor_clear_controls.sv#L70) |
| [`KL-UVM-017`](rules/guide/KL-UVM-017.md) | 2 | 0 | [`endian_controls.sv:72`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/endian_controls.sv#L72) |
| [`KL-UVM-018`](rules/guide/KL-UVM-018.md) | 2 | 0 | [`ral_bus_controls.sv:35`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/ral_bus_controls.sv#L35) |
| [`KL-UVM-019`](rules/guide/KL-UVM-019.md) | 1 | 1 | [`ral_item_controls.sv:55`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/ral_item_controls.sv#L55) |
| [`KL-UVM-020`](rules/guide/KL-UVM-020.md) | 6 | 2 | [`queue_empty_controls.sv:37`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/queue_empty_controls.sv#L37) |
| [`KL-UVM-021`](rules/guide/KL-UVM-021.md) | 1 | 0 | [`tr_state_controls.sv:118`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/tr_state_controls.sv#L118) |

The [control for `012`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/base_event_controls.sv#L113-L118) passes an array element indexed by a loop variable. The rule requires a constant, as in the linked suite example. Twelve sites in eight suite files matched filenames in six groups of the [upstream failure ledger](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/docs/failures.csv) (L036, L040, L041, L098, L136 and L157). Tests intentionally exercise boundaries. Counts measure sites to review, without establishing a defect or the cause of any failure.

### Reproduction

Run after building, with room for two fresh sibling checkouts. Omitting `--kirima-uvm` selects the [earlier seven-check evaluation](#uvm-contracts).

```sh
git clone https://github.com/kurochan001/kirima-uvm.git ../kirima-uvm
git -C ../kirima-uvm checkout --detach 9c4ed797e6c548fa7c8fb445095e44477062c0c8
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py &&
  python3 tools/fetch_uvm.py --lock third_party/kirima-uvm-fix.lock)
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --kirima-uvm ../kirima-uvm \
  --binary build/kirima-lint --jobs 5 > kirima-uvm-evaluation.json
```

Both libraries use `UVM_NO_DPI`. Only the fix build adds `KIRIMA_UVM_FIX_ALL`. Text search only selects suite candidates. It includes comments and can miss names introduced by macros. The driver analyzes batches of 24 and splits incomplete batches. The `controls` and `suite` groups record sites deduplicated by rule, scope, path, line and column. `officialVariants` records the retry macros and results separately.

We also compared the [existing 2,040 files in 2,976 configurations](#suite-pitfalls) against the [previous revision](https://github.com/kurochan001/kirima-lint/tree/47733f3f7b5aab0840350ccb3a5a478e37955272) with both defaults and the existing `*-pitfalls.toml` settings. Exit codes, IDs, lines, severity and fingerprints were identical, including the six previously incomplete default runs.

<a name="series-verification"></a>

## Eleven checks from six kirimasim projects

[Rule details and upstream links](rules/README.md#series-verification) · [Reproduction script](../tools/evaluate_series.py)

On 2026-12-31 we linted SystemVerilog sources on Linux. Each count covers only the specified rule ID. W2 uses both sides of an upstream fix. Other inputs include excerpts and controlled edits. We did not run a CPU, simulator, formal engine or AMS bridge.

| Project | Rule | Inputs and findings |
|---|---|---|
| [kirimasim-bench W2 fix](https://github.com/kurochan001/kirimasim-bench/commit/048abfd43ec572791c135497813d77bb7af35802) | `KL-RTL-052` | Two grants in `workloads/w2/tb.sv` before the fix (instruction and data, lines 57 and 63), zero afterwards. A stub supplies only the parameters and ports of `ibex_core`. |
| kirimasim-formal-native | `KL-RTL-051` | A comparison driving `y[0]` gave one finding when reading `y[2:0]` and zero with `y[3:1]`. |
| kirimasim-formal-native | `KL-SVA-014`, `015` | Two calls on a `[0:1]` vector, `$rose` and `$fell`. Directly forwarding `request` to the child gave one finding, gating it with `request && full` gave zero. |
| kirimasim-formal | `KL-SVA-016` | Identical `cnt < 3` bounds in the assumption and assertion gave one finding. Changing just the assertion to `cnt < 2` gave zero. |
| kirimasim-regress | `KL-TB-019` | The original guard on `REGFILE` gave zero findings. Discarding the result before the file read gave one. |
| kirimasim-ams | `KL-AMS-001` | One finding in `ambiguous.sv` and zero after renaming one signal to `auxSense`. |

**Additional cases.** Separately from these 13 inputs, [kirimasim #432](https://github.com/kurochan001/kirimasim/issues/432) gave zero `KL-COV-009` findings with its guarded method and one with `b.cg.sample()` directly after the copy. Moving the constant assignment before construction in [#467](https://github.com/kurochan001/kirimasim/issues/467) reduced `KL-COV-010` from one to zero. The `const'(k) == k` comparison in [#435](https://github.com/kurochan001/kirimasim/issues/435) gave one `KL-SVA-013` finding. These checks highlight source semantics and do not diagnose simulator defects.

`KL-TB-020` draws on [kirimasim-regress observations](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/notes/m1c-proposal.ja.md#L31-L44). The recorded `vvp -n` version returned zero for `$error` followed by `$finish`, so the adapter also checks the log. [Regression tests](../tests/test_series_tb.py) detect adjacent calls and exclude `$fatal` and separate branches.

**Reproduction.** After building, run the first command for seven suites including examples and controls for all eleven rules. Only the 13 inputs in the table require five upstream histories in sibling directories. Skip cloning if these are already available. The script reads pinned sources with `git show`, verifies analysis completion and counts, and prints locations as JSON.

```sh
ctest --test-dir build -R '^series_' --output-on-failure
for repo in kirimasim-bench kirimasim-formal-native kirimasim-formal kirimasim-regress kirimasim-ams
do
  git clone "https://github.com/kurochan001/$repo.git" "../$repo"
done
python3 tools/evaluate_series.py --binary build/kirima-lint
```

Use `--repos` to specify another parent directory. Include both the W2 fix and its parent.

**Compatibility.** Across the [same 2,040 files in 2,976 configurations](#suite-pitfalls), defaults and existing `*-pitfalls.toml` configurations matched the [previous revision](https://github.com/kurochan001/kirima-lint/tree/7d4b4c7406985994576f34e43f5a161a82e8b7ec) on exit status, rule ID, line, severity and `fingerprint`. Six configurations remained incomplete. With `rtl-series.toml` or `tb-series.toml` the new rules reported 15 sites in nine files (one `KL-SVA-013`, nine `014` and five `016`), with no exit status changes. These include deliberate boundary tests, so the counts do not measure defects. The separate AMS configuration was outside this sweep.

<a name="verification"></a>

## Adder, races, timing and UVM trials

[Scope and sources of the ten checks](rules/README.md#verification) · [Pinned trials](../tools/evaluate_verification.py) · [UVM controls](../tools/evaluate_verification_uvm.py)

On 2027-01-01 we analyzed 16 configurations from four pinned repositories, plus two configurations using the UVM package. The table counts only the indicated rule. All trials used static analysis without simulation.

| Input | Rule | Findings |
|---|---|---|
| kirima-db adder | `KL-RTL-053` | One on line 6 where the eight-bit sum is widened to nine bits. None in `adder_fixed.sv` |
| Width converter, DMA and descriptor DMA | `KL-TB-021` | At [aabb243](https://github.com/kurochan001/lsi-verification-handbook/tree/aabb243ffcc5ae33b3bd06cc387a39840b5c3056), one in the converter. With `STALL_PERIOD=0`, zero in DMA and one in descriptor DMA. With `2`, one and two respectively. Four distinct sites overall. All five configurations clean at [bfa9e79](https://github.com/kurochan001/lsi-verification-handbook/commit/bfa9e79f793166c1bccf81d2bd208592d728e8cc) |
| kirimasim-bench W2 | `KL-TB-023` | One at `tb.sv` line 101. Waiting for the falling edge before release clears it. The CPU is represented by a port declaration only |
| kirimasim-vscode timing.sv | `KL-TB-024` | Both 4 → 5 ns and 10 → 11 ns give 1 ns against a 3 ns limit. The two findings on lines 16 and 19 disappear with 3 ns waits |
| kirima-db UVM recorder | `KL-TB-022` | One at `adder_tb.sv` line 16 for a single open shared by multiple methods |
| Handbook [reg_seq_pkg.sv](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-reg-sequences/tb/reg_seq_pkg.sv#L235-L239) | `KL-UVM-022` | Broad SCRATCH and STATUS exclusions on lines 235 and 236. No findings for the narrower exclusions on lines 237–239 |

A separate run loaded [Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) with `UVM_NO_DPI`. Direct and forwarded resource settings, an undrained queue and FIFO arbitration triggered one finding each from `KL-UVM-022` through `024`. These checks reported none for the four controls or inside the library. Minimal examples cover [preserving Z](rules/guide/KL-RTL-054.md) and [null handles](rules/guide/KL-TB-025.md).

**Compatibility.** Across [2,040 files in 2,976 configurations](#suite-pitfalls) we compared defaults and the existing `rtl-series.toml` and `tb-series.toml` configurations against [311d8a1](https://github.com/kurochan001/kirima-lint/tree/311d8a1b950863a483702d636c1260843675876a). Exit status, rule ID, line, severity and `fingerprint` matched throughout. The same six configurations remained incomplete. The new configurations added one `KL-TB-023` finding each in [test_array_nba_part_select_index.sv](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch7/test_array_nba_part_select_index.sv#L66) and [test_always_ff_corner.sv](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_always_ff_corner.sv#L238) for `rst_n = 1` immediately after a rising edge. Exit codes were unchanged. These sites still need review for any run-time impact.

**Reproduction.** The first command runs the five new suites after building. The pinned trials need the four Git histories below. Skip cloning existing repositories and use `--repos` for a different parent directory.

```sh
ctest --test-dir build -R '^(verify_|verification_guides)' --output-on-failure
for repo in kirima-db kirimasim-bench kirimasim-vscode lsi-verification-handbook
do
  git clone "https://github.com/kurochan001/$repo.git" "../$repo"
done
python3 tools/evaluate_verification.py --binary build/kirima-lint
```

For the UVM trials, extract the distribution archive (SHA-256 `4664ac015f23c72106dd785906aa874d70932ea63f74b85de1e32fa5339c15eb`) and point `--uvm-src` at the directory containing `uvm_pkg.sv`. The first command below checks all 18 configurations in the table. The second checks the eight UVM examples and controls.

```sh
src=../1800.2-2020.3.2/src
python3 tools/evaluate_verification.py --binary build/kirima-lint --uvm-src "$src"
python3 tools/evaluate_verification_uvm.py --binary build/kirima-lint --uvm-src "$src"
```

<a name="runtime"></a>

## Six checks for inactive verification code

[Rule details](rules/README.md#runtime) · [Configuration](../examples/tb-runtime.toml)

The detection criteria come from IEEE 1800-2023 and minimal examples written for this project. On 2027-01-01 we ran static analysis on macOS with slang `9ab65473`. No simulation was run. The counts below cover only the six new rules.

| Input | Analyzed scope | Findings |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | 24,896 files checked one at a time. 21,575 completed and 3,321 exited with 2 | 24 `KL-COV-011` in 20 files, none from the other five rules |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820) | All five builds completed | None |
| [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/7ebb1c962f49276fe19670221043f298e0581467) | The first build completed | None |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/e5ea8120bea68376c005914488476633c1e0b90a) | 568 of 2,829 files contain related constructs. 555 completed | None |
| [Reproduction of deletion during traversal](https://github.com/kurochan001/kirimasim-uvm-tests/blob/e5ea8120bea68376c005914488476633c1e0b90a/docs/repro/2026-12-04/unregister_foreach_delete.sv) | One file | One `KL-TB-026` |

All 24 `KL-COV-011` findings are covergroups that are never sampled in the same file. These tests exercise options, syntax or invalid code, so the count does not represent defects. The UVM template and DDR projects contain `foreach` loops that find an element, delete it and immediately `break` or `return`. The checks leave them alone as designed.

**Mutations.** We added one mistake at a time to a temporary copy of the UVM template.

| Mistake | Count | Detected |
|---|---:|---|
| Remove `break` or `return` after `delete` | 3 | `KL-TB-026` in all three |
| Remove the `cg_next.sample(...)` call | 1 | `KL-COV-011` |
| Add `join_any` and `disable fork` after `join_none` | 1 | `KL-TB-027` |
| Invert the level in an interface's `default disable iff` | 2 | None |

The last two are outside the scope of `KL-SVA-017`. It derives the level from an asynchronous reset in an `always_ff` of the same module. In this template the reset registers are in other modules.

**Not yet confirmed.** Neither these inputs nor the mutations produced a finding for `KL-TB-028`, `KL-RAND-005` or `KL-SVA-017`. Only regression tests with examples written for this project cover them. The false positive rate on real projects is unmeasured for all six rules.

**Compatibility.** With `KL_WITH_TIDY=OFF`, we compared the build with [`483382f`](https://github.com/kurochan001/kirima-lint/tree/483382fa3447a78faeeae4c9eb28bfe1bced698c), before these rules were added. Files selected at a fixed interval from kirimasim-tests were checked with the `rtl` and `tb` defaults, and again with the 102 existing optional rules in the sample configurations. Exit codes and findings matched in all 14,940 runs.

**Reproduction.** After building, run the six suites covering triggers, controls and the guide examples. The scripts used for the external measurements are not included.

```sh
ctest --test-dir build -R '^runtime_' --output-on-failure
```

<a name="soc"></a>

## Six RISC-V SoC checks across 18 configurations

[Detection criteria and guides](rules/README.md#soc) · [Reproduction script](../tools/evaluate_soc.py) · [kirimasim-riscv-soc `6156193`](https://github.com/kurochan001/kirimasim-riscv-soc/tree/6156193a676473f1da41e8eac26a6f68a2cfa229)

### Upstream observations

- **Sv39 instruction page fault.** A jump to a non-executable page reached the [8,192](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/results/cva6-m7a-5.json#L128)-cycle limit while the compressed interface waited on `compressed_ready` in an all-zero CV-X-IF response. After the testbench asserted readiness and rejected the offload, the test finished in [936](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/results/cva6-m7a-5-cvxif.json#L141) cycles. `KL-TB-029` checks the port connection behind this change.
- **Trap vector selection.** In the [CVA6 M7a-4](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/CVA6.ja.md#L77-L88) reproducer, kirimasim 0.7.5 VM failed to settle at 2 ns when the inputs differed. Writing the mux output once per path allowed completion at 4 ns. `KL-RTL-056` targets this specific compatibility case.
- **Interrupts and monitoring.** Controls reflect the timer rearming and PLIC threshold checks in [CVA6 M7a-6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/CVA6.ja.md#L122-L148), and the fault injections in [Ibex M6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/IBEX.ja.md#L96-L106). Only `d_response` detected the missing response at cycle 12. Only `d_idle` detected the duplicate at cycle 13. Each property covers a separate failure mode.

### Static checks with kirima-lint

All 18 configurations below completed analysis on 2027-01-01. We did not rerun upstream simulations. Mutations are temporary changes to test detection. Counts cover only the specified rules.

| Inputs and conditions | Configurations | Findings |
|---|---:|---|
| CV-X-IF connections from [225eea1](https://github.com/kurochan001/kirimasim-riscv-soc/blob/225eea1c1558e71084f52b1acd7aa01dc530ca54/sim/cva6/core.svh#L7) and [49704d4](https://github.com/kurochan001/kirimasim-riscv-soc/blob/49704d4a52aa0a4586cee9a3ab94d76f23c6b903/sim/cva6/core.svh#L8-L10) with a minimal port declaration | 2 | One `KL-TB-029` before the fix and none afterwards. Separate slang warnings for open outputs are excluded |
| Complete [vector_repro.sv](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/vector_repro.sv) with and without `VECTOR_MUX` | 2 | One `KL-RTL-056` on line 20, none with the define |
| Complete Ibex `soc_bus.sv` and `uart.sv`, plus the gated timer expression from CVA6 `config.svh` | 5 | Both originals clean. One `KL-RTL-055` each for Ibex `>`, Ibex `==` and CVA6 `>` |
| Interrupt equations from `io_devices.svh` and `linux_devices.svh` | 5 | Both originals clean. Replacing `>` with `>=` produced one `KL-RTL-057` in each S-only mutation and two for the M and S mutation |
| Four properties from `verification.svh` and the monitor exit from `soc_tb.sv` | 4 | Original clean. Removing either `d_response` or `d_idle` yielded one `KL-SVA-018` each. Retaining the assertions while removing `#1` gave one `KL-TB-030` |

**Compatibility.** For the [same 2,040 files in 2,976 configurations](#suite-pitfalls), defaults and the existing `rtl-verification.toml` and `tb-verification.toml` profiles matched [`550f2d1`](https://github.com/kurochan001/kirima-lint/tree/550f2d1f820f55db6dee09197921dfa4fa202fce) on exit status, rule ID, line, severity and recorded `fingerprint`. Selecting all three new checks per profile produced no additional findings or exit status changes. Six configurations remained incomplete.

**Reproduction.** The first command runs the five new suites. The next two reproduce the pinned trials. Skip cloning if the Git history is already available. Locations for extracted examples refer to the generated input.

```sh
ctest --test-dir build -R '^soc_' --output-on-failure
git clone https://github.com/kurochan001/kirimasim-riscv-soc.git ../kirimasim-riscv-soc
python3 tools/evaluate_soc.py --repo ../kirimasim-riscv-soc --binary build/kirima-lint
```

<a name="handbook"></a>

## Ten checks from the LSI verification handbook and comparison of fixes

[Detection criteria](rules/README.md#handbook) · [Reproduction script](../tools/evaluate_handbook.py) · [lsi-verification-handbook `81480a8`](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85)

### Sources before and after each fix

On 2027-01-01 we analyzed these inputs on macOS with slang `9ab65473`. The table lists all 25 configurations of the reproduction script and counts only the rule under test.

| Input | Configurations | Result |
|---|---:|---|
| AXI response reordering, before and after its [fix](https://github.com/kurochan001/lsi-verification-handbook/commit/980d87cea08fcfe1c9522c309f130363b19db5f3) | 2 | `KL-RTL-058` reports two sites before, one for writes and one for reads, and none after |
| Performance monitor, before and after its [fix](https://github.com/kurochan001/lsi-verification-handbook/commit/45f853d93a9cd7a8a6976bd0c51b14ac0d35842f), with `SLOTS` at 2 and at the default of 4 | 4 | `KL-RTL-059` reports one site, before the fix with `SLOTS=2`. None with `SLOTS=4`, where the loop covers every entry, and none after |
| APB registers and APB UART, before and after their [fix](https://github.com/kurochan001/lsi-verification-handbook/commit/0c037651409e49317409a4bbba2622878dbd89c5) | 4 | `KL-RTL-062` reports one site in each before and none after |
| Error limit of an activation function, before and after its [fix](https://github.com/kurochan001/lsi-verification-handbook/commit/3dfd03a9cd96391a17005cd4d36efecbdf35bc49) | 2 | `KL-TB-031` reports one site before and none after |
| Expected values for MXFP4, before and after their [fix](https://github.com/kurochan001/lsi-verification-handbook/commit/7cc489cf593dc71090f0cc595aa260e86130154d) | 2 | `KL-TB-032` reports one site before and none after |
| [Scan logic](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-scan-atpg/rtl/scan_logic.sv) and a mutation that removes the fault inputs from the function arguments | 2 | `KL-RTL-060` reports nothing in the current source and one site on each of seven wires in the mutation |
| [Six SVA probes](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/probes/eval.sv) and the [order property](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/sva/pat_order.sv) | 7 | `KL-SVA-019` reports one site in each of the five recorded as wrong and none in the two evaluated correctly |
| Code in the current revision, an [image DMA](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-image-soc/rtl/image_dma.sv#L31) and a [top-K proof harness](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-topk/topk_formal.sv#L35) | 2 | One `KL-RTL-062` and one `KL-RTL-060` |

A standalone simulation of the image DMA confirmed its finding. A write during reset completes with `pready = 1`, and the value is missing after the release. In the SoC example that contains this DMA, the CPU leaves reset later, so this write does not occur. The top-K harness is used only for proofs with Yosys.

No faulty revision remains for `KL-RTL-061`, `KL-SVA-020` and `KL-COV-012`. Their criteria come from the [verification record](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/PROVENANCE.md) and minimal examples written for this project. The case behind `KL-COV-012` was an analog circuit test that counted its startup reset as a reset during operation.

### Behavior of the guide examples

We ran the ten pairs from the guide. Each triggering example showed the described problem and its control did not. Icarus Verilog 14.0 (development) ran `KL-RTL-058`–`062` and `KL-TB-031`–`032`, Verilator 5.052 and 5.054 ran `KL-SVA-019` and `KL-COV-012`, and Yosys 0.70 read `KL-SVA-020`.

### Measured sequences on Verilator

The table compares the cycles of violations required by the standard with the reports of each release. Both releases used the same traces. We worked out the expected cycles by hand.

| Form | Expected violations | 5.052 | 5.054 |
|---|---|---|---|
| `a \|=> !c[*0:6] ##1 (c && w==1)` | 10 | 4, 9, 10 | 4, 9, 10 |
| `a \|=> !c[*0:$] ##1 (c && w==1)` | 10 | None | None |
| `a \|=> c[->1] ##0 (w==1)` | 10 | None | None |
| `a \|=> (!a) throughout c[->1]`, completed in the next cycle | None | 6 | 6 |
| `(a, x = v) ##1 c \|-> w == x` | 11 | 11 | 11 |
| `(a, x = v) ##2 c \|-> w == x` | 12 | 4, 12 | 4, 12 |
| `(a, x = v) ##1 c[->1] \|-> w == x` | 10 | 5, 10 | 5, 10 |
| `a ##[1:5] c \|-> w==1` | 10 | None | 10 |
| `a \|-> ##[1:5] c ##1 b` | 7, 12 | None | Unsupported error |
| `a \|=> c[->1]`, `a ##1 c[->1] \|-> w==1`, `a \|-> ##[1:$] (c && w==1)` and `a \|=> (!a) until_with c` | As required for each trace | Match | Match |

The `##2` form was correct when `v` kept the same value. This suggests that a later sample of `v` replaces the captured one. We did not examine the Verilator source.

### Number of findings

| Input | Analyzed | Findings |
|---|---|---|
| All `.sv` and `.v` files of lsi-verification-handbook `81480a8` | 1,119 configurations made from the DUT lint targets and the top module of each other file. 1,070 completed. The other 49 need UVM or generated files | Three sites from the table above and one `KL-RTL-062` in a JTAG test model |
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | 24,896 files, one at a time with both `rtl` and `tb`. Each profile completed for 21,575 files. The other 3,321 exited with status 2 | Four `KL-SVA-019` in three files and one `KL-RTL-060`. None from the other eight rules |

All five findings in kirimasim-tests match the intended pattern. The four `KL-SVA-019` sites use delay ranges that hide violations on 5.052. The `KL-RTL-060` site belongs to a test of signals that a function reads directly. Each file was analyzed alone, so precision on complete designs remains unmeasured.

**Effect on existing checks**  We compared this version with its parent, [`3e388da`](https://github.com/kurochan001/kirima-lint/tree/3e388da5a30ba18922d68ac120408906b358a255). We checked 2,075 evenly spaced files from kirimasim-tests with the `rtl` and `tb` defaults and again with the 137 existing optional checks. Exit codes and JSON output matched in all 8,300 configurations. `KL-TB-008` was left out, as it needs a file order.

**Reproduction**  After building, the first command runs the three regression suites. The other two compare the pinned revisions.

```sh
ctest --test-dir build -R '^handbook_' --output-on-failure
git clone https://github.com/kurochan001/lsi-verification-handbook.git ../lsi-verification-handbook
python3 tools/evaluate_handbook.py --repo ../lsi-verification-handbook --binary build/kirima-lint
```

<a name="semantics"></a>

## Eleven checks for values and ordering set by the language

[Rule details](rules/README.md#semantics) · [RTL configuration](../examples/rtl-semantics.toml) · [TB configuration](../examples/tb-semantics.toml)

The detection criteria come from IEEE 1800-2023 and minimal examples written for this project. On 2027-01-01 we ran static analysis on macOS with slang `9ab65473`. No simulation was run. The counts below cover only the eleven new rules.

| Input | Analyzed scope | Findings |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1) | 5,856 simulation files that expect no error, some checked as both `rtl` and `tb`. 7,061 of 7,152 runs completed and 91 exited with 2 | 78 in 35 files, listed below |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | 500 of 2,842 files: 350 with related constructs and a random 150 of the rest. 406 completed. Uses Accellera UVM 2020.3.1 | None |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) | All five builds completed as `rtl` and `tb` | None |

| Rule reported in kirimasim-tests | Findings | Files | Reported code |
|---|---:|---:|---|
| `KL-TB-037` | 53 | 22 | Delays finer than the time precision, mostly in tests of rounding itself |
| `KL-SVA-021` | 12 | 6 | Unbounded `##[m:$]`, `[->n]` and `[=n]` |
| `KL-TB-040` | 8 | 2 | Clocking variables read right after `@(posedge clk)` |
| `KL-RTL-063` | 2 | 2 | Streams of 8 and 16 bits assigned to 32-bit variables |
| `KL-TB-033` | 2 | 2 | Static initializers that read a variable and `$time` |
| `KL-TB-034` | 1 | 1 | Recursion in a static function |

We read the source of all 78 findings and confirmed that each meets its criteria. These tests exercise the language itself, so the count does not represent defects. The first version of `KL-TB-035` mistook the operand of `release` for a read. This measurement exposed the mistake, which is fixed and covered by a regression test.

**Mutations.** We added one mistake at a time to a temporary copy of the UVM template. In all 17 cases, only the intended rule reported one finding.

| Mistake | Count | Detected |
|---|---:|---|
| Replace `@(….cb)` on a virtual interface with the clock edge | 4 | `KL-TB-040` |
| Add `wait fork` right after the `join_none` that starts a monitor | 9 | `KL-TB-038` |
| Change the consequent of an assertion to `##[1:$]` | 3 | `KL-SVA-021` |
| Change the half period of a clock to the integer `5 / 2` | 1 | `KL-TB-036` |

**Not yet confirmed.** Neither these inputs nor the mutations produced a finding for `KL-TB-035`, `KL-TB-039` or `KL-RAND-006`. Only regression tests with examples written for this project cover them. The false positive rate on real projects is unmeasured for all eleven rules.

**Compatibility.** With `KL_WITH_TIDY=ON`, we compared the build with [`05562de`](https://github.com/kurochan001/kirima-lint/tree/05562de53103bd3fdd2753a736082be0a2b66885), before these rules were added. The comparison used 2,040 files from kirimasim-tests in 2,976 configurations, each with the defaults and with `*-pitfalls.toml`. Exit codes and findings matched in all 5,952 runs.

**Reproduction.** After building, run the six suites covering triggers, controls and the guide examples. The scripts used for the external measurements are not included.

```sh
ctest --test-dir build -R '^semantics_' --output-on-failure
```

<a name="suite-findings"></a>

## Eleven checks from test fixes and tool differences in kirimasim-tests

[Rule details](rules/README.md#suite-findings) · [RTL configuration](../examples/rtl-suite.toml) · [TB configuration](../examples/tb-suite.toml)

Measured on 2027-01-02 on macOS with slang `9ab65473`. The counts below cover only the eleven new rules.

### Sources before and after each fix

| Original case | Rule | Before | After |
|---|---|---:|---:|
| [Monitor for deferred assertions](https://github.com/kurochan001/kirimasim-tests/commit/4e9c592684e53cdfc414eaf2851132932348deaa) | `KL-RTL-066` | 1 | 0 |
| [#4](https://github.com/kurochan001/kirimasim-tests/issues/4) [State machine read through VPI](https://github.com/kurochan001/kirimasim-tests/commit/4cd51898aaf89f991dbc843c2273a26235b43d6d) | `KL-TB-047` | 1 | 0 |
| [#90](https://github.com/kurochan001/kirimasim-tests/issues/90) [Sequence methods](https://github.com/kurochan001/kirimasim-tests/commit/67b4acd9cd06db9227a97ab9255fed97b275ab65) | `KL-TB-047` | 1 | 0 |
| [#109](https://github.com/kurochan001/kirimasim-tests/issues/109) [Edges of two clocks](https://github.com/kurochan001/kirimasim-tests/commit/bf788cd1192fc477d9d5498126920488bc650758) | `KL-TB-048` | 1 | 0 |
| [#42](https://github.com/kurochan001/kirimasim-tests/issues/42) [Default output skew](https://github.com/kurochan001/kirimasim-tests/commit/d41ba3533ad383042b2723ba1b30b68afadd4246) | `KL-TB-049` | 2 | 2 |

The fix for [#42](https://github.com/kurochan001/kirimasim-tests/issues/42) changed only the expected values. The test deliberately reads the value before the update, so both findings remain.

### Number of findings

| Input | Analyzed scope | Findings |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1) | 7,943 files directly in the chapter directories, one at a time as `rtl` and as `tb`. Each profile completed for 6,010 files. The other 1,933, which include tests that expect an error and tests with several files, exited with 2 | 219 in 92 files, listed below |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | 2,829 files as `tb`, 2,647 completed. Uses Accellera UVM 2020.3.2 | `KL-TB-051` at 7 places, all in tests that combine `$fatal` and `final` |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) and [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | All eight valid builds completed as `rtl` and `tb` | None |

| Rule reported in kirimasim-tests | Findings | Files | Reported code |
|---|---:|---:|---|
| `KL-TB-050` | 177 | 66 | 149 virtual calls, 22 queue slices, 3 string comparisons, 2 `disable fork`, 1 `wait` |
| `KL-TB-051` | 18 | 16 | 9 `final` procedures, 5 large decimals, 2 streams, 2 `stop()` calls |
| `KL-RTL-068` | 13 | 8 | 10 typedef dimensions, 3 signed elements |
| `KL-RTL-069` | 7 | 5 | 5 large decimals, 2 streams |
| `KL-TB-049` | 4 | 2 | Tests of the output skew of clocking blocks |

The findings of the four tool-specific rules are exactly what these conformance tests exercise. None of the reported files is recorded as matching its expected output on the tool in question. The first version also reported handles that can only refer to one type of object, and `wait (q.size() != 0)`. This measurement exposed both mistakes, which are fixed and covered by regression tests.

The first version of `KL-TB-050` also reported many places in UVM sources. Icarus Verilog 13.0 cannot compile UVM 2020.3.2, so the rule now ignores inputs that contain `uvm_pkg`.

### Mutations

| Input and change | Mutations | Detected |
|---|---:|---|
| Remove the only `$finish` from a kirimasim-tests test with a clock | 438 | `KL-TB-047` in 419. The other 19 are out of scope: 8 call `$fatal` and 11 use a `program` |
| Change `if (!$cast(…))` to `void'($cast(…))` in the UVM template and the DDR project | 2 | `KL-TB-053` in 2 |
| Swap an assignment to an intermediate variable with the statement that reads it, in combinational blocks of kirimasim-tests | 2 | `KL-RTL-066` in 2 |
| Remove the type and range of a kirimasim-tests parameter set to `'1` | 1 | None. `KL-RTL-067` does not apply because the value is only passed to `$display`, not used in a wider expression or target |

The counts include only mutations whose analysis completed. Another 25 removals of `$finish` and 2 swaps did not complete and are excluded.

In a UVM environment, `uvm_pkg` itself calls `$finish`. Removing the call to `run_test` therefore does not trigger `KL-TB-047`.

### Running the guide examples

We ran the eleven pairs from the guide on three simulators. "Differs" means that the triggering example gave a different result from the control, so the mistake became visible.

| Rule | Result of the triggering example under the standard | Icarus 13.0 | Verilator 5.054 | kirimasim 0.7.5 |
|---|---|---|---|---|
| `KL-RTL-066` | The old value, 1 | Differs (1) | 4 | Differs (1) |
| `KL-RTL-067` | `01` if the parameter has one bit | Differs (`01`) | Differs (`01`) | Differs (`01`) |
| `KL-RTL-068` | -4 | Differs (124) | -4 | -4 |
| `KL-RTL-069` | `00000000B2D05E00` | Same | Differs (`FFFFFFFFB2D05E00`) | Same |
| `KL-TB-047` | Never ends | Differs | Differs | Differs |
| `KL-TB-048` | Both orders are allowed | Differs (no output) | Differs (no output) | Prints |
| `KL-TB-049` | 0, before the update | Unsupported | Differs (0) | Differs (0) |
| `KL-TB-050` | 2 elements | Differs (4 elements) | 2 elements | 2 elements |
| `KL-TB-051` | Runs `final` | Runs | Differs (does not run) | Runs |
| `KL-TB-052` | Does not print `done` | Prints | Prints | Differs (no output) |
| `KL-TB-053` | The earlier value, 7 | Unsupported | Differs (7) | Differs (7) |

We also confirmed each Icarus Verilog and Verilator form with separate minimal examples. The results for Verilator 5.052 come from the [differences recorded](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052) in kirimasim-tests. Only 5.054 was run here.

**Not yet confirmed.** Detection by `KL-RTL-067` and `KL-TB-052` was confirmed only with minimal examples written for this project. `KL-RTL-067` stays silent when an untyped `'1` is only passed to `$display`, even though the printed value changes. The false positive rate on real projects is unmeasured for all eleven rules.

**Compatibility.** We compared the build with [`0834ce2`](https://github.com/kurochan001/kirima-lint/tree/0834ce2171f06f07fe459e18e5d08f26ead3d013), before these rules were added. The comparison used the [same 2,040 files in 2,976 configurations](#suite-pitfalls), each with the defaults and with all earlier opt-in checks except `KL-TB-008`. Exit codes and findings matched in all 5,952 runs.

**Reproduction.** After building, run the four suites covering triggers, controls and the guide examples. The scripts used for the external measurements are not included.

```sh
ctest --test-dir build -R '^suite_' --output-on-failure
```

<a name="uvm-suite"></a>

## Seven checks from kirimasim-uvm-tests

[Rule details](rules/README.md#uvm-suite) · [Configuration](../examples/tb-uvm-suite.toml) · [Evaluation script](../tools/evaluate_uvm.py)

**Sources.** The detection criteria come from IEEE 1800-2023, IEEE 1800.2-2020, the Apache-2.0 source of [Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) and minimal examples written for this project. [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) showed where to look. Its [published results](https://github.com/kurochan001/kirimasim-uvm-tests/actions/runs/53046942322) are context only. They are from kirimasim 0.7.5 on 2026-12-31, with Accellera UVM 2020.3.2 and with [Kirima UVM v2020.3.2-1](https://github.com/kurochan001/kirima-uvm/tree/7260efe885abf9a58dcc9ae7b0da41b5ad2b9734) in fix mode. No simulation was run for this evaluation.

**Static analysis.** On 2027-01-02 we added the seven checks to [`3852513`](https://github.com/kurochan001/kirima-lint/tree/3852513cd10271a176a243fc8ed1316489c43767) and analyzed all 2,829 test files of the suite at [`801e229`](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) with each library on macOS arm64. We used a Release build with `KL_WITH_TIDY=ON` and slang `9ab65473`. The fix mode of both Kirima UVM releases defines `KIRIMA_UVM_FIX_ALL`.

| Library | Complete | Incomplete, expected to fail elaboration | Incomplete, other |
|---|---:|---:|---:|
| Accellera 2020.3.2 | 2,647 | 99 | 83 |
| [Kirima v2020.3.2-1](https://github.com/kurochan001/kirima-uvm/tree/7260efe885abf9a58dcc9ae7b0da41b5ad2b9734) in fix mode | 2,703 | 100 | 26 |
| [Kirima v2020.3.2-2](https://github.com/kurochan001/kirima-uvm/tree/ea64f614826a57aedfca7a62e0f690b1ccb32e29) in fix mode | 2,703 | 100 | 26 |

Files with slang errors are incomplete. Some negative tests construct a virtual class or extend an abstract one on purpose. The other incomplete files mostly use members that the library does not declare.

Sites are counted without duplicates. A test counts when it contains a site or includes a helper file that does. The last column pairs the published results of those tests: fail with Accellera and pass in fix mode, or pass with both.

| Rule | Sites with Accellera | Sites with v2020.3.2-1 / -2 | Tests with Accellera | Published results |
|---|---:|---:|---:|---:|
| [`KL-TB-054`](rules/guide/KL-TB-054.md) | 0 | 8 external / 0 | 0 | – |
| [`KL-UVM-025`](rules/guide/KL-UVM-025.md) | 8 | 6 / 6 | 4 | 2 / 2 |
| [`KL-UVM-026`](rules/guide/KL-UVM-026.md) | 3 | 3 / 3 | 3 | 3 / 0 |
| [`KL-UVM-027`](rules/guide/KL-UVM-027.md) | 1 | 1 / 1 | 1 | 1 / 0 |
| [`KL-UVM-028`](rules/guide/KL-UVM-028.md) | 16 | 16 / 16 | 4 | 4 / 0 |
| [`KL-UVM-029`](rules/guide/KL-UVM-029.md) | 24 | 24 / 24 | 15 | 8 / 7 |
| [`KL-UVM-030`](rules/guide/KL-UVM-030.md) | 1 | 1 / 1 | 1 | 1 / 0 |

- 19 of the 28 tests with a site fail with Accellera and pass in fix mode. The other nine pass with both. They use the reported construct without depending on the difference. For example, `test_mam_cfg_modes_forward_89.sv` checks that `mode` is stored, not how it affects allocation. The checks describe the construct, so these findings are expected.
- `KL-UVM-025` reports `get_connected_to` and `get_provided_to` in classes derived from `uvm_port_base` with all three libraries. IEEE 1800.2-2020 5.5.2.9 and 5.5.2.10 declare them `pure virtual`, but all three libraries declare them non-virtual. The two `uvm_resource_pool` sites do not appear with Kirima UVM, whose fix mode declares those methods virtual.
- `KL-TB-054` reports no site in the suite's own code. With Kirima v2020.3.2-1 in fix mode it reports eight external sites expanded from `KIRIMA_UVM_*` macros: four writes in `uvm_vreg.svh`, one read in `uvm_mem_mam.svh` and three reads in `uvm_reg_adapter.svh`. It reports none with Accellera or v2020.3.2-2.
- The first version of `KL-UVM-025` also reported 21 methods that the `uvm_sequence_library_utils` macro declares. The first version of `KL-UVM-027` missed the suite test that reports the error in a helper method. Both were fixed before this measurement, with regression tests.

**Compatibility.** We compared the build with [`3852513`](https://github.com/kurochan001/kirima-lint/tree/3852513cd10271a176a243fc8ed1316489c43767) in the [UVM contracts](#uvm-contracts) and [Kirima UVM](#kirima-uvm) evaluations of the same script. Both JSON reports were identical. This covers 293 suite files with two libraries and 311 suite files plus 97 control files with two libraries. All 102 CTest suites passed.

**Not measured.** We did not repeat the analysis of the 2,829 files with `KL_WITH_TIDY=OFF`, ASan and UBSan, or on Linux. The [CI run at `7903eb6`](https://github.com/kurochan001/kirima-lint/actions/runs/53163070132) covers the regression tests. All 102 suites passed on Linux with slang-tidy and on macOS with ASan and UBSan. The false positive rate on projects outside the suite is unmeasured for all seven rules.

**Reproduction.** After building, run the two suites. The second command takes about two minutes with a local clone of the suite that contains the three libraries.

```sh
ctest --test-dir build -R '^uvm_suite' --output-on-failure
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --suite-checks --jobs 8

<a name="issues"></a>

## Fifteen checks from kirimasim's verification and issues

[Rule details](rules/README.md#issues) · [RTL configuration](../examples/rtl-issues.toml) · [TB configuration](../examples/tb-issues.toml)

The candidates come from issues, specifications and regression tests of [kirimasim](https://github.com/kurochan001/kirimasim/tree/be8c90ca02191bbfe89e4eced58f8d7bee82401f). Each criterion is based on a clause of IEEE 1800-2023 and a minimal example written for this project. On 2027-01-02 we ran static analysis on macOS with slang `9ab65473`. No simulation was run for this evaluation. The counts below cover only the fifteen new rules.

| Input | Analyzed scope | Findings |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | 19,795 simulation files that expect no error, 1,153 of them also as `rtl`. 20,845 of 20,948 runs completed and 103 exited with 2 | 160 in 66 files, listed below |
| [kirimasim `tests/suite`](https://github.com/kurochan001/kirimasim/tree/be8c90ca02191bbfe89e4eced58f8d7bee82401f/tests/suite) | 27,603 simulation files that expect no error, 2,173 of them also as `rtl`. 29,726 of 29,776 runs completed and 50 exited with 2 | 1,615 in 1,470 files, listed below |
| [lsi-verification-handbook](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85) | 192 example directories as `rtl` and `tb`. 127 completed as a whole, and 37 files completed on their own. 13 directories and 110 separate files exited with 2 | 11 `KL-TB-046` in 11 testbenches |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | A random 500 of 2,842 files. 456 completed. Uses Accellera UVM 2020.3.1 | None |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) and [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | Five and three builds in `mixed` mode, all completed. Excludes five builds whose parameters the design rejects | None |

| Rule | Findings / files in kirimasim-tests | Findings / files in `tests/suite` | Reported code |
|---|---:|---:|---|
| `KL-COV-013` | 8 / 5 | 24 / 20 | Bins and transitions removed entirely by `ignore_bins` or `illegal_bins` |
| `KL-RAND-007` | 0 | 13 / 13 | `a[i + 1]` and `a[i - 1]` without a condition on `i` |
| `KL-RAND-009` | 3 / 3 | 4 / 4 | Ranges such as `[100:102] := 1` beside an item of equal or higher weight |
| `KL-RAND-010` | 0 | 1 / 1 | `a.size() > 0` as the only limit |
| `KL-RTL-064` | 0 | 7 / 7 | Intra-assignment delays and waits in `always @*` |
| `KL-SVA-022` | 142 / 51 | 1,102 / 1,041 | Pass actions that count or print, run on vacuous success |
| `KL-SVA-023` | 3 / 3 | 5 / 4 | `$assertoff` and `$assertkill` without a restart |
| `KL-TB-042` | 2 / 2 | 279 / 279 | `output` arguments written before and after a delay |
| `KL-TB-043` | 1 / 1 | 157 / 101 | Members read in `always_comb`, `always_latch` and `always @*` |
| `KL-TB-044` | 1 / 1 | 23 / 23 | `disable` of a block in a class task |

We read one line of every reported file in kirimasim-tests and every distinct form in `tests/suite`, where generated variants repeat most forms. All of them meet the criteria. These tests exercise the language itself, so the counts do not represent defects. The eleven handbook testbenches declare `clk` without a value, assign 0 in an `initial` block and drive their stimulus on `negedge clk`.

The trials also exposed false positives, now fixed and covered by regression tests. Early versions reported variables that the waiting process writes, objects created in the same `always_comb`, methods that only write their object, tasks whose calls never overlap and pass actions that test the antecedent.

A review before the merge into `main` found more problems with examples written for it, all fixed. `KL-TB-045` reported loops that end with the read for the next round, and `$fscanf` formats whose trailing white space reads up to the end of the file. `KL-RTL-064` overlooked a second read after a delay written as a macro and did not detect `wait`. `KL-SVA-023` reported `$assertoff` in a task called under a condition. `KL-TB-044` and `KL-TB-046` followed the same function once for every call path and might not finish on deep call graphs. We selected 10,780 configurations relevant to the five changed checks from the two test collections above. Their findings were the same before and after the fixes.

**Mutations.** We added one mistake at a time to a temporary copy of the UVM template. In 20 of 21 cases, only the intended rule reported one finding.

| Mistake | Count | Detected |
|---|---:|---|
| Widen `ignore_bins` to cover every value of another bin | 2 | 2 `KL-COV-013` |
| Add a pass counter to an implication | 15 | 15 `KL-SVA-022` |
| Change `:/` to `:=` in a `dist` range | 2 | 2 `KL-RAND-009` |
| Set the clock to 1 in an `initial` block instead of its declaration | 1 | 1 `KL-TB-046` |
| Call `$assertoff` in an `initial` block | 1 | None |

The template restarts one module with `$asserton(0, u_stat)`. `KL-SVA-023` stays silent when the design contains any restart, so it missed the last mistake.

**Not yet confirmed.** Neither these inputs nor the mutations produced a finding for `KL-RTL-065`, `KL-TB-041`, `KL-TB-045` or `KL-RAND-008`. Only regression tests with examples written for this project cover them. The false positive rate on real projects is unmeasured for all fifteen rules.

**Compatibility.** With `KL_WITH_TIDY=ON`, we compared the build with [`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23), before these rules were added. The comparison used 1,000 files from kirimasim-tests in 1,093 configurations, each with the defaults and with `*-pitfalls.toml`. Exit codes and findings matched in all 2,186 runs. A build with ASan and UBSan also analyzed 600 files from the two test collections with both sample configurations. It reported no error in 1,200 runs.

**Reproduction.** After building, run the seven suites covering triggers, controls and the guide examples. The scripts used for the external measurements are not included.

```sh
ctest --test-dir build -R '^issues_' --output-on-failure
```

<a name="constant"></a>

## Three checks from examples in public code, and three corrected checks

[Rule details](rules/README.md#constant) · [RTL configuration](../examples/rtl-constant.toml) · [TB configuration](../examples/tb-constant.toml)

We reviewed conference papers, question sites and fixes in public projects, and chose forms with real examples. The detection criteria come from IEEE 1800-2023 and minimal examples written for this project. No simulation was run.

We measured the build on 2027-01-02, with this change applied to [`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23). The environment is Ubuntu 24.04 (Linux arm64), GCC 13.3, Release, slang `9ab65473` and slang-tidy.

### Examples in public code

Each run used the listed module as the top and completed.

| Rule | Site | Finding |
|---|---|---|
| [`KL-RTL-070`](rules/guide/KL-RTL-070.md) | verilog-ethernet [`ptp_td_leaf.v` line 914](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_td_leaf.v#L914) and [`ptp_clock_cdc.v` line 724](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_clock_cdc.v#L724) | `~time_err_int_reg == 0` is always false for the 24-bit and 20-bit integrators |
| [`KL-RTL-070`](rules/guide/KL-RTL-070.md) | CVA6 [`ariane_regfile_fpga.sv` lines 112 and 123](https://github.com/openhwgroup/cva6/blob/7d2b978773fc581087422eb3f7c90a8634202403/core/ariane_regfile_fpga.sv#L112-L123) | `~waddr_i[j] != 0` is always true for the 5-bit address |
| [`KL-RTL-071`](rules/guide/KL-RTL-071.md) | verilog-ethernet [`arp.v` line 50](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/arp.v#L50), and line 38 of [`ip_complete.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ip_complete.v#L38), [`udp_complete.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/udp_complete.v#L38) and [`udp_complete_64.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/udp_complete_64.v#L38) | `125000000*30` gives -544967296 instead of 3750000000 |
| [`KL-RTL-071`](rules/guide/KL-RTL-071.md) | verilog-ethernet [`ip_complete_64.v` line 38](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ip_complete_64.v#L38) | `156250000*30` gives 392532704 instead of 4687500000 |

The CVA6 module has no write port with its default parameters, so we set `NrCommitPorts` to 2. `KL-TB-055` follows a [fix in OpenTitan](https://github.com/lowRISC/opentitan/commit/db7b58618a904a9223fce5dd40d64997b26fba4f). We did not analyze the OpenTitan source itself.

### Number of findings

| Input | Completed analysis | `KL-RTL-070` | `KL-RTL-071` | `KL-TB-055` |
|---|---|---:|---:|---:|
| 20 public design repositories (18 configurations) | 844 files, 245,558 lines | 1 | 2 | 0 |
| [kirimasim-tests `78729ea`](https://github.com/kurochan001/kirimasim-tests/tree/78729ead83ab313204125015210520e966deca44) | 19,988 of 23,304 files | 0 | 0 | 6 |

The table above includes the three sites in the public designs. When another module overrides a parameter, the finding counts at the override. The six sites in kirimasim-tests are in four files that test the treatment of X digits itself.

We removed design files that need other IP to elaborate, and analyzed kirimasim-tests one file at a time. The 3,316 incomplete files include tests that expect an error.

The designs are Ibex, common_cells, axi, CVA6, verilog-axi, verilog-ethernet, CV32E40P, verilog-pcie, verilog-uart, verilog-i2c, SERV, DarkRISCV, biRISC-V, secworks aes, sha256 and chacha, Corundum, Snitch, VeeR EL2 and PicoRV32.

### Corrected checks

| Rule | Change | Result |
|---|---|---|
| [`KL-UVM-006`](rules/guide/KL-UVM-006.md) | Skip a branch that is limited to items | False positives fell from 10 to 0 in 223 completed files. These are from the 233 files in [kirimasim-uvm-tests `801e229`](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) that send items or sequences, with [Accellera UVM 2020.3.1](https://github.com/accellera-official/uvm-core/tree/78c06547a2a0a29b3dc9dcafae62b75b2ff61544) |
| [`KL-SVA-009`](rules/guide/KL-SVA-009.md), [`KL-SVA-008`](rules/guide/KL-SVA-008.md) | Add `##[+]`, `##[*]` and `a[+]` | No change. Neither input above has these forms, so only the regression tests cover them |
| [`KL-SVA-017`](rules/guide/KL-SVA-017.md) | Add comparisons with a constant 0 or 1 | Same as above |

The 10 findings of `KL-UVM-006` were in five tests that pass a child sequence to `` `uvm_do ``, `` `uvm_send `` or `` `uvm_rand_send ``. slang still reports one `slang/dynamic-cast-const` for each expansion of these macros.

**Compatibility.** We enabled every earlier `--check` except `KL-TB-008` and compared the JSON findings with `3e0ab19`. All 17,937 findings in 36 runs on the public designs matched. So did all 42,651 findings in 7,768 runs on 3,884 files, every sixth file of kirimasim-tests in path order.

**CTest.** We ran the regular build with slang-tidy, and a build without slang-tidy that instruments both the CLI and slang with ASan and UBSan, with `KL_FULL_MATRIX=1`. All 104 suites passed in both. This run does not include validation against the official SARIF 2.1.0 schema, macOS or x86-64.

**Review before the merge.** Small examples exposed two problems, now corrected. `KL-RTL-070` reported the opposite result for a signed comparison such as `int'(~cnt) > 0`. `KL-RTL-071` also reported constants that a condition such as `W < 32 && …` keeps from being evaluated. The measurements above predate these corrections.

**Corrections after the merge.** The review had left some missed cases and false positives, now corrected.

| Rule | Correction |
|---|---|
| `KL-RTL-070` | Missed a value that passes through `?:`, as in `~(en ? cnt : b) == 0`, and a comparison with a calculated constant, as in `~cnt == N - 1` |
| `KL-UVM-006` | Reported a branch with combined conditions, as in `if (child != null && child.is_item())` |
| `KL-SVA-017` | Missed comparisons of a signed one-bit reset, such as `srst_n == 1'sb1` and `srst_n != 0` |

We compared the checks with random expressions that constant functions in slang evaluated for every input. `KL-RTL-070` reported 2,699 of 21,200 expressions, all with the right result. For `KL-SVA-017`, the finding and the reset level agreed in all 47,200 conditions. `KL-UVM-006` still reports nothing in 51 files of kirimasim-uvm-tests that completed with the real UVM library. The findings of all other checks were the same in 2,118 runs.

**Not yet confirmed.** We have not measured how many mistakes `KL-TB-055` finds in the assertions of real projects. `KL-RTL-071` also reports a constant that is only compared with 32-bit unsigned signals, where the result can still be right.

**Reproduction.** After building, run the regression tests and check two sites in [verilog-ethernet `77320a9`](https://github.com/alexforencich/verilog-ethernet/tree/77320a9471d19c7dd383914bc049e02d9f4f1ffb).

```sh
ctest --test-dir build -R '^constant_' --output-on-failure
build/kirima-lint --check KL-RTL-070 ../verilog-ethernet/rtl/ptp_clock_cdc.v
build/kirima-lint --check KL-RTL-071 --top arp ../verilog-ethernet/rtl/arp.v \
  ../verilog-ethernet/rtl/arp_cache.v ../verilog-ethernet/rtl/arp_eth_rx.v \
  ../verilog-ethernet/rtl/arp_eth_tx.v ../verilog-ethernet/rtl/lfsr.v
```

The repository does not include the scripts that counted the findings and compared the earlier checks.
