# kirima-lint development plan

[日本語](PLAN.ja.md) · [README](../README.md)

**Development build `0.1.0-dev` · 2027-01-02 · [Guide validation](EVALUATION.md#guide-checks)**

kirima-lint checks Verilog and SystemVerilog RTL intended for synthesis and SystemVerilog verification code. It flags code that compiles but may behave differently from what the author intended. See the [build instructions](../README.md) and [rule specifications](rules/README.md).

<a name="prototype-status"></a>

## Current implementation and next checks

The [206 rules](rules/README.md#rule-index) include eight defaults, 195 individually selectable checks and three synthesis checks. See the [38 configurations](CONFIG.md#check-sets) and [example validation results](EVALUATION.md#guide-checks).

**RTL coverage extension**　[Issue #2](https://github.com/kurochan001/kirima-lint/issues/2) added the two patterns missed in [the review for #1](https://github.com/kurochan001/kirima-lint/issues/1): [bus transfers in multi-assignment blocks](rules/guide/KL-RTL-017.md) and [reconvergence after masking one input](rules/guide/KL-RTL-020.md). Joins with masks on both sides and conditional captures remain outside current detection.

| Phase | Available in this repository | Next checks |
|---|---|---|
| P0–P3 | [Eight default rules across profiles and an optional synthesis policy](rules/README.md#rule-index), [11 priority decisions](PITFALLS.md), [reproducible settings](CONFIG.md), [known debt and time-limited waivers](POLICY.md) | Check CI on each OS and review entries created before the fingerprint changes for a trial release |
| P1–P5 editor integration | [Bilingual fixtures and previews](EDITOR.md), [720 cases comparing editor and SARIF ranges](SARIF.md) | Run the [shared VS Code checks](#vscode-plan) for highlighting, declaration links, cancellation and rechecking in the editor |
| P4 | Dedicated UVM, SVA, coverage and AMS checks and [evaluation notes](EVALUATION.md#guide-checks) | Measure precision separately for pinned projects and labelled examples. Keep version-specific advice optional and defer a general rule for pitfall 29. |
| P5–P6 | [Pre-regression lint gate](GATE.md) and [single-finding review](REVIEW.md) | Verify consumption by regress and kirima-db and evaluate proposed changes on independent cases |
| P7 | Four experiments on process transfers, resets, reads before assignment and objections | Keep these disabled by default and assess accuracy on naturally occurring findings |

The exit criteria in §6 guide future decisions. Track prototype tests and confirmation in external tools separately.

## 1. Who needs what information?

| Audience | Questions | Evidence to include |
|---|---|---|
| RTL designers | Does the synthesis scope include unsupported constructs? Are there mistakes in signedness, widths, connections or resets? | Declarations and effective expression types, widths after parameter elaboration, affected instances and configurations |
| Verification engineers | Can a comparison miss a failure? Can disabling a check remove stimulus? Do constraints express the intended conditions? Can a configuration lookup fail silently? | Inputs that defeat a check, the declarations that names resolve to and how the code uses return values |
| Reviewers and AI assistants | Which findings did a change introduce? What went unchecked? | Stable IDs, related locations, rationale, exceptions and tests to run after a fix |

**Synthesizability.** Distinguish language violations, constructs excluded by the selected synthesis policy, legal code that warrants attention and style issues. Support varies across ASIC and FPGA targets and tools, so each finding should identify the applicable policy and its basis. A clean report guarantees neither successful synthesis nor functional correctness.

**Out of scope.** The initial version will not implement synthesis, simulation, exhaustive CDC/RDC analysis, timing analysis or formal proof. Actual comparison counts, assertion antecedent activations and the unreachability of missed coverage points require execution or proof. Automatic rewrites, blanket suppression without justification and sending source code to external AI services are also outside the initial scope.

## 2. Four diagnostics to try first

The [test inputs and controls](../tests/cases/rules.json) exercise the detection conditions for each rule. Choose a fix according to the design or test intent.

### KL-RTL-001 Arithmetic right shift of a part-select from signed data

```systemverilog
module shift_example(input logic signed [15:0] sample,
                     output logic [7:0] a,
                     output logic signed [7:0] b);
  assign a = sample[7:0] >>> 1;
  assign b = $signed(sample[7:0]) >>> 1;
endmodule
```

![Shifting an unsigned slice of 8'h80 gives 8'h40. Casting it to signed before shifting gives 8'hc0.](images/signed-shift.svg)

A part-select yields an unsigned value. With `8'h80` in the low eight bits, `a` is `8'h40` and `b` is `8'hc0`. To treat the low byte as signed, cast it **before** shifting. For zero fill, `>>` makes the intent clear. If the shift should operate on all 16 bits, reconsider where to select the byte.

If slang reports `unsigned-arith-shift` for the same operation, combine the findings and show where the signedness changed.

### KL-TB-001 A comparison that can miss a four-state mismatch

```systemverilog
module check_example;
  task automatic check(input logic [7:0] got, exp);
    if (got != exp) $error("mismatch");
  endtask

  task automatic check_known(input logic [7:0] got, exp);
    if ($isunknown({got, exp}) || (got !== exp)) $error("bad data");
  endtask
endmodule
```

With `got = 8'b0000_000x` and `exp = 8'b0000_0000`, the first task's `!=` returns X, so the error branch does not run. If any X or Z is an error, check explicitly as in the second task. If identical X or Z values in corresponding positions should match, `!==` alone suffices. For masked comparisons, first decide which bits to compare.

The rule covers `!=` as the entire condition of an `if` that directly calls `$error` or `$fatal` on true. It excludes two-state pairs and paths where the analysis can establish that both operands are known. See [guard conditions](rules/README.md#kl-tb-001).

### KL-RAND-001 Stimulus generation depends on evaluating an immediate assertion

```systemverilog
module random_example;
  class item;
    rand bit [7:0] data;
  endclass
  initial begin
    automatic item tr = new();
    assert (tr.randomize());
  end
endmodule
```

A run configuration that skips assertion expression evaluation may also skip stimulus generation. If randomization is mandatory, replace the `assert` statement with `if (!tr.randomize()) $fatal(1, "randomize failed");`. If the specification calls for a retry on failure, write that branch explicitly. A call outside the assertion expression with a separate result check falls outside this rule.

### KL-RAND-002 Both names in an inline constraint resolve to the same member

```systemverilog
module constraint_example;
  class item;
    rand bit [7:0] addr;
  endclass
  initial begin
    automatic item tr = new();
    automatic bit [7:0] addr = 8'h42;
    if (!tr.randomize() with { addr == addr; }) $fatal(1, "failed");
    if (!tr.randomize() with { this.addr == local::addr; }) $fatal(1, "failed");
  end
endmodule
```

Both operands of the first constraint resolve to `tr.addr`, so the constraint does not select the caller's value of `8'h42`. The second uses `this.addr` for the object's member and `local::addr` for the caller's variable. The two calls illustrate the difference. Check the resolved symbols, any same-named declaration in the enclosing scope and the declaration locations. Spelling alone is insufficient. If `randomize-var-shadow` or a self-comparison diagnostic identifies the same cause, combine the findings and show how the two operands resolve.

### What do existing diagnostics catch?

We analyzed the four modules above separately with the default settings of `pyslang 12.3.0`. For each syntax tree, we created a `Compilation`, added the tree, called `getRoot()` and collected `getAllDiagnostics()`. There were no syntax or semantic errors.

| Example | Compilation warnings from pyslang | Current CLI result |
|---|---|---|
| RTL shift | One `unsigned-arith-shift` | `KL-RTL-001` incorporates the warning and links the declaration and part-select |
| Four-state comparison | None | `KL-TB-001` shows an input that bypasses error reporting |
| Immediate assertion | None | `KL-RAND-001` identifies stimulus that depends on assertion evaluation |
| Inline constraint | Two `randomize-var-shadow` warnings | `KL-RAND-002` groups both with the subsequent `tautological-self-compare` diagnostic |

We reran the four examples individually with the CLI using slang `9ab65473`. The shift used `rtl` and the others used `tb`. Each produced one warning and exit code 1. The [regression tests](../tests/test_cli.py) also check the original diagnostics and controls.

## 3. Architecture and existing tools

![slang resolves types and hierarchy. kirima-lint combines findings from the shared analysis and optional slang-tidy checks before applying policy.](images/analysis.svg)

- The CLI uses C++20, CMake and [slang](https://sv-lang.com/). The syntax tree tracks source locations and macro expansions. The semantic AST resolves types, names, parameters and hierarchy. Additional analysis checks drivers and control flow. Python handles tests, evaluation and report verification.
- The [build](../CMakeLists.txt) pins slang `9ab65473`, the revision [used by kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/cmake/Dependencies.cmake#L32-L45). The CLI runs independently of the kirimasim executable. Builds can omit slang-tidy.
- JSON feeds the [reference reader](EDITOR.md), [regression gate](GATE.md) and [single-finding review](REVIEW.md). Section 8 covers proposed integration with VS Code, regress and run databases, along with the scope of AI review. Plans include checking the build on WSL2 alongside Linux x86-64 and macOS arm64.
- Inventory [slang diagnostics](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt) and [slang-tidy checks](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59). Run the pinned version to verify the conditions that enable each diagnostic and the defaults.
- Merge findings only when a rule mapping, configuration, target expression and source location establish a common cause. Preserve the original check names, messages and origins. Keep distinct expressions or causes separate even on the same line. When analysis is incomplete, record which checks could not run and why.

## 4. Scope and candidate extensions

The table includes possible extensions. See the [rule index](rules/README.md#rule-index) for the 206 current rules and their options, and [29 common pitfalls](PITFALLS.md) for examples and controls.

Eleven [checks from kirimasim-tests](rules/README.md#suite-pitfalls) are available individually or in two configurations. The [RTL set](../examples/rtl-pitfalls.toml) covers unpacked array order and carry loss in a concatenation. The [testbench set](../examples/tb-pitfalls.toml) covers process handles, associative array traversal, reduction widths, distribution weights, constraint arithmetic, one-hot checks, deferred assertion actions, transition bins and toggle measurement. Review intentional uses on real projects before enabling these checks by default.

The [seven checks from kirimasim-uvm-tests](rules/README.md#uvm-contracts) use bound types, constants and connection direction. The [two-library evaluation](EVALUATION.md#uvm-contracts) distinguishes deliberate negative tests from unexpected failures. Actual factory products, runtime handles and remaining packer capacity still need dynamic verification.

[Eight SVA checks from kirimasim-formal-tests](rules/README.md#sva-formal) cover incompatible constraints and sample timing. The [211-input comparison](EVALUATION.md#sva-formal) separates seven general checks from advice about `disable iff` on one fork revision. Use a formal engine for reachability across state transitions.

[Nine checks from kirimasim-unr](rules/README.md#unr-coverage) help review the mapping between code coverage and named covers. The [33-file evaluation](EVALUATION.md#unr-coverage) distinguishes four-state behavior, updates within a time slot and multiple goals sharing one predicate. Reachability proofs and exclusion decisions remain separate.

[Ten checks from DDR mutation tests](rules/README.md#ddr) review address handling, update priority, bus control, time and decisions. The [one-mutation-at-a-time trial](EVALUATION.md#ddr) separates structural findings from timing and event combinations that still need simulation.

Added [nine checks from the UVM template](rules/README.md#template) and extended `KL-RTL-042` to enabled counter increments. The [evaluation](EVALUATION.md#template) separates address and readback mutations, coverage accounting and DPI-C compatibility.

Added [twelve checks from Kirima UVM](rules/README.md#kirima-uvm) covering configuration names, responses, register accesses and recording. The [evaluation](EVALUATION.md#kirima-uvm) separates the upstream simulation results from static analysis with two libraries.

Added [eleven checks from six projects](rules/README.md#series-verification). The [evaluation](EVALUATION.md#series-verification) includes W2 before and after its fix and controls that vary one condition at a time.

Added [two RTL, five TB and three UVM checks](rules/README.md#verification). The [evaluation](EVALUATION.md#verification) compares revisions of an adder, a width converter and DMA examples and checks UVM examples and controls with the Accellera package.

Added [six checks for inactive verification code](rules/README.md#runtime), derived from IEEE 1800-2023 and minimal examples written for this project. The [evaluation](EVALUATION.md#runtime) separates rules observed on real testbenches from those covered only by regression tests.

Added [six RISC-V SoC checks](rules/README.md#soc). The [trials](EVALUATION.md#soc) distinguish the CV-X-IF fix and standalone trap-vector reproducer from mutations of interrupt comparisons and bus monitors.

Added [ten checks from the LSI verification handbook](rules/README.md#handbook). The [evaluation](EVALUATION.md#handbook) separates five checks with sources before and after a fix from five derived from records and minimal examples.

Added [eleven checks for values and ordering set by the language](rules/README.md#semantics). The criteria come from IEEE 1800-2023 and minimal examples written for this project. The [evaluation](EVALUATION.md#semantics) separates findings in public tests, mutations of a testbench and rules covered only by regression tests.

Added [eleven checks from test fixes and tool differences in kirimasim-tests](rules/README.md#suite-findings). The [evaluation](EVALUATION.md#suite-findings) separates rules that find the original mistakes from rules covered only by mutations or minimal examples.

Added [seven checks for differences in UVM library behavior](rules/README.md#uvm-suite). The [evaluation](EVALUATION.md#uvm-suite) lists the sites found with three libraries and relates them to the published test results.

Added [fifteen checks from kirimasim's verification and issues](rules/README.md#issues). They cover patterns behind simulator reports and regression tests that an author can correct in the source. The [evaluation](EVALUATION.md#issues) separates findings in public tests, mutations of a testbench and rules covered only by regression tests.

Added [three checks for comparisons decided by constants and X](rules/README.md#constant) and corrected the criteria of three existing checks. The [evaluation](EVALUATION.md#constant) separates the examples in public code, the number of findings in public designs and tests, and the points covered only by regression tests.

For future candidates, compare [closed kirimasim bugs](https://github.com/kurochan001/kirimasim/issues?q=is%3Aissue%20is%3Aclosed%20label%3Abug) with their regression tests. Separate simulator defects from source patterns a designer can review. Check existing slang and kirima-lint diagnostics and provide a minimal example and a closely matched control for each new candidate.

Four [CDC synchronizer checks](rules/README.md#cdc-stages) and six [RTL update and condition checks](rules/README.md#rtl-behavior) are available as opt-ins. Defaults are unchanged. Regression tests cover diagnostic locations, controls and merging with existing warnings.

P2 now includes [four opt-in RTL design quality checks](rules/README.md#rtl-quality) and [two CDC reconvergence checks](rules/README.md#cdc). The diagrams show a direct multi-bit CDC transfer (`017`) or the join after independent synchronization of one source (`019`) or two sources (`020`).

The [review of 38 labelled sites](EVALUATION.md#rtl-review) found 18 actionable hits and four intentional exceptions. They include the two initial misses, a bus transfer in a block with multiple assignments (`017`) and reconvergence after masking (`020`). Neither original public project produced an added finding, so real-project precision is still unknown.

| Area | Checks to try first | Implementation and safeguards against false positives |
|---|---|---|
| Language and connections | Implicit nets, width truncation and extension, sign conversions, unconnected ports | Reuse `implicit-net`, `width-trunc`, `width-expand` and `sign-conversion`. Account for intentionally open ports, constants and black boxes. |
| RTL | Inferred latches, multiple drivers, missing assignments in combinational logic, shifts | Reuse checks such as `inferred-latch`. Recognize intentional latches, legal tri-state drivers and inactive generate branches. |
| Synthesis policy | Delay controls, dynamic object creation and file I/O in processes intended for synthesis | Identify the target hierarchy and policy. Distinguish testbench-only code and explicit exclusions. Support for initial values depends on the target. |
| Coding conventions | Blocking assignments in `always_ff`, nonblocking assignments in `always_comb`, `casex` | Consider the tidy checks `AlwaysFFBlocking`, `AlwaysCombNonBlocking` and `NoCaseX`. Account for temporary variables and local coding conventions. |
| Testbench | Comparisons that miss X/Z, discarded return values, mismatches between format and display width | Limit analysis to error handling, effective types and format arguments. Use an advisory when the intended display width is unclear. |
| Constrained randomization | Side effects in immediate assertions, shadowed names, handling of randomization failures, overlapping distribution items | Distinguish unused results, explicit discards and results passed to wrappers. Reuse `unused-result`, `NoVoidCastOfRandomize` and `DistItemsOverlap`. |
| UVM | Discarded results of `uvm_config_db::get` or `compare`, potentially unmatched objections | Resolve the declaring method's owner. Account for optional settings, custom reporting and objections dropped in another method. Schedule checks requiring path analysis for P7. |
| SVA | Reliance on `$past` at the first sample, evaluation during reset, constant antecedents | Report the clock, available history and disable conditions. Use dynamic checks to establish whether antecedents fired or assertions passed vacuously. |
| Coverage | Configurations that include instrumentation in the measured scope, potentially hard-to-reach bins | Require a resolved target hierarchy. Use regression and UNR results to establish actual counts and unreachability. |
| Data flow and races | Reads and writes on the same event, reads before assignment, unintended state retention | Show the relationship between clock events and processes, with possible counterexamples. Mark paths beyond the analysis boundary as undetermined. |

## 5. CLI usage and report format

### Inputs and profiles

Pin source order, compilation units, top, include search order, macros and parameters in a [configuration file](CONFIG.md). The default language version is `1800-2023`. Use `--std` to select `1800-2017` or `1364-2005`. The [two project trials](EVALUATION.md) use Accellera UVM 2020.3.2.

| Profile | Default checks | Additional options |
|---|---|---|
| `rtl` (default) | Connections, widths, drivers and `KL-RTL-001`–`003` | Enable the synthesis policy with `--synthesis portable` |
| `tb` | Comparisons, display formats and randomization | Select UVM, SVA and coverage rules with `--check` |
| `mixed` | Common checks plus RTL and TB checks according to each input's role | Classify inputs with `--rtl-dir` and `--tb-dir`. Shared, external and unclassified files receive common checks only |

Use `--external-dir` to count external findings separately. New external warnings also affect the gate. For a macro expansion without an exact range, inspect `unmappedReason` and use the [verified related locations](EDITOR.md).

```bash
cd tests/editor
../../build/kirima-lint --profile rtl --top shift_example rtl/shift.sv
../../build/kirima-lint --profile tb tb/check.sv --lang ja --format json
../../build/kirima-lint --config project/lint.toml --format sarif
```

<a name="lint-report"></a>

### Sample output

All three commands return 1 because of warnings. The second reports only `got != exp` on line 3 of [tb/check.sv](../tests/editor/tb/check.sv). The following fields come from the [full English report](../tests/editor/tb/report.en.json) generated with `--lang en`.

```json
{
  "schema": "kirima-lint.report/1",
  "profile": "tb",
  "complete": true,
  "clean": false,
  "gate": "fail",
  "exitCode": 1,
  "findings": [
    {
      "ruleId": "KL-TB-001",
      "severity": "warning",
      "summary": "An X result skips the error branch.",
      "location": {
        "column": 9,
        "endColumn": 19,
        "endLine": 3,
        "line": 3,
        "path": "tb/check.sv"
      },
      "evidence": {
        "example": {
          "leftValue": "8'b0000000x",
          "lhs": "got",
          "result": "1'bx",
          "rhs": "exp",
          "rightValue": "8'b00000000"
        },
        "fourState": true,
        "leftType": "logic[7:0]",
        "operator": "!=",
        "rightType": "logic[7:0]"
      },
      "status": "new"
    }
  ]
}
```

- Use `KL-<area>-<number>` for IDs. Never reuse a retired number. For each rule, record applicability, exceptions, positive and negative examples, potential side effects of fixes, the standard edition and verified clause numbers. Cite the source of project-specific conventions.
- Severity is `error`, `warning` or `advice`. Confidence (`high`, `medium` or `low`) reflects the evidence for the detection conditions. It does not predict harm. English and Japanese reports share IDs, verdicts and locations.
- The [JSON schema](../schemas/report.schema.json) also covers tool and ruleset versions, configuration, input identities and execution status. Tests compare results with [SARIF 2.1.0](SARIF.md).

### Locating a finding in the editor

- Resolve `path` relative to the selected workspace folder. Lines and UTF-8 byte columns start at 1. Include the start and exclude the end. A tab occupies one byte, a leading UTF-8 BOM occupies three bytes on line 1 and CRLF counts as one line break. Use only character boundaries. Convert both ends to the editor's UTF-16 offsets after verifying the source.
- Record the SHA-256 of each input byte sequence, including headers, in `inputs`. Use `configSha256` for the effective configuration. Follow the [serialization and verification procedure](EDITOR.md) to check the selected run against local files.
- If the configuration, inputs or range cannot be verified, keep the finding in the report and omit the editor mark and fix. Preserve the original coordinates for review.

### Known findings, waivers and exit codes

Following the [handbook's guidance on findings](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/docs/method/lint-and-waivers.ja.md), distinguish unresolved findings already acknowledged (`known-debt`) from narrowly scoped exceptions with a reviewed justification (`waived`).

1. Show all findings on the first run and output a proposed baseline separately. Adopt it after review. Even in differential mode, analyze the target configuration to catch new findings caused by dependency changes.
2. Match findings by ID, configuration, relative path and features of the declaration or expression. Moving a line alone should not create a new finding. Flag ambiguous matches for review. If a check fails or a rule is disabled, leave any resulting missing findings unresolved.
3. [Waivers](POLICY.md) require `ruleId`, `fingerprint`, `reason`, `reviewer` and `expires`. The UTC expiration date is inclusive. Ambiguous matches stay new. Errors cannot be waived.
4. `complete` indicates that the requested analysis finished. `clean` requires completion with zero findings before waivers. `gate` reports the outcome under the selected policy. A differential check can pass with `clean: false`. By default, any new `warning` or `error` fails the gate. An `advice` finding is informational. A partial report must carry `complete: false`, `clean: false` and `gate: "incomplete"`.

[Exit codes](GATE.md) are 0 for a pass, 1 for a completed analysis that fails the policy, 2 for incomplete analysis due to configuration, input, syntax or elaboration problems, and 3 for an internal error or failure to run a requested check. Never treat incomplete analysis as zero warnings.

## 6. Roadmap

Each phase advances when it meets its exit criteria. The current prototype implements a subset of this plan.

| Phase | Deliverables | Exit criteria |
|---|---|---|
| P0 Specification | First drafts of language scope, profiles, rule catalog, output schema and exit codes | Review when the four examples should and should not trigger findings, map them to existing diagnostics and agree on implementation scope. |
| P1 Analysis infrastructure | Pinned slang revision, CLI, file lists, diagnostic merging, text and JSON output, CI and the [VS Code prototype](#vscode-plan) | Analyze small RTL and testbench examples. Distinguish syntax errors, unresolved tops and failed external checks. Reproduce types and locations in English and Japanese. |
| P2 RTL and synthesis | `KL-RTL-001`, connection, width, signedness and latch checks, synthesis policy and a tidy integration prototype | Run controls covering parameter variations, intentional exceptions and duplicate reports of a common cause. Check the RTL in the teaching examples. |
| P3 Testbench and randomization | `KL-TB-001`, `KL-RAND-001`, `KL-RAND-002`, format checks, suppression and differential analysis | Verify positive and negative cases for all four examples, macro locations, waiver expiration and partial failures in CI. Consider a first trial release for users. |
| P4 UVM, SVA and coverage | Type-aware UVM checks, sampling and history advisories, coverage scope checks | Analyze pinned revisions of the UVM template and DDR. Document false positives, unsupported syntax and exceptions per rule where disclosure is permitted. |
| P5 External integration | JSON compatibility tests, SARIF, project-wide lint in VS Code, regress and kirima-db integration | Check samples with actual consumers. Unsupported versions, missing data and corrupt reports must never appear successful. Verify build and smoke tests in kirima-meta. |
| P6 AI assistance | Review output limited to evidence, related locations, verification steps and suggested fixes | Obtain the same diagnostics and verdict for identical inputs with or without AI. Use hidden cases to evaluate incorrect fixes, weakened checks and decisions to defer judgment. |
| P7 Advanced analysis | Prototypes for data flow, races between processes and path analysis for resets and objections | Show the basis and limits of each finding with minimal examples and counterexamples. Measure time, memory and false positives. Keep experimental rules off by default. |

<a name="vscode-plan"></a>

### VS Code integration from P1

**What you can check here.** The [reference reader](EDITOR.md) verifies saved reports and previews changes. The [range tests](SARIF.md) compare UTF-16 conversions with SARIF. Lint on save and applying changes in the table below are acceptance targets for the extension.

kirima-lint owns the [report format](#lint-report) and the examples. The [kirimasim-vscode plan](https://github.com/kurochan001/kirimasim-vscode/blob/main/docs/lint.md) covers the editor, execution and user confirmation. The phase numbers below belong to kirima-lint.

| Phase | Available from kirima-lint | Extension acceptance checks |
|---|---|---|
| P1 | Saved JSON for the RTL and testbench prototypes in §2 with ranges, short messages, evidence and example values | Open a report manually. Check the underline, end-of-line summary, hover detail and Problems entry for each finding. |
| P2 | A reproducible configuration and `relatedLocations` for resolved declarations using the same coordinates | Opt in to lint on save. Follow the part-select to the declaration of `sample`. A late result after another edit must leave no stale marks. |
| P3 | `remedies` with the intent and side effects of each choice, plus `new`, `known-debt` and `waived` status | Preview a Quick Fix for the chosen X/Z policy. Cancel without editing, or confirm and rerun. Keep acknowledged findings and waivers distinct. |
| P5 | Project-wide reports by configuration and a separate lint outcome for regression runs | Compare the CLI and editor across multiple files. Keep incomplete analyses, policy failures and DUT test failures distinct. |

**Shared acceptance case.** Pin both revisions. Import the P1 sample reports, then repeat with fresh CLI output. Expect one `KL-TB-001` on `got != exp` in `check` and one `KL-RTL-001` on `sample[7:0]` in the assignment to `a`. Expect neither rule on the controls `check_known` and `b`. Repeat in both languages with Japanese text and an emoji in a comment before the expression, a BOM and CRLF. The same expressions must be marked exactly once.

### Checks before a trial release

1. Verify [rule examples and controls](../tests/cases/rules.json), [parameter and configuration handling](../tests/test_config.py) and [saved reports](../tests/test_saved.py) on both operating systems. Review changes to entries created with older fingerprints before accepting them.
2. Use the [mixed fixture](../tests/editor/project/) to check highlights and cancellation in the editor and confirm that the regression runner reads the lint decision.
3. Review outstanding findings by rule in the [two public trials](EVALUATION.md). Keep experimental checks opt-in until accuracy can be assessed on real examples. Defer environment-specific item 29. Obtain permission before incorporating external sources.

## 7. Evaluation cases and acceptance criteria

| Input or evidence | What to evaluate |
|---|---|
| [Six paired examples and an explicit discard](PITFALLS.md#small-comparison-cases) | The current CLI reports no findings on the six controls. The explicit discard produces one advisory with `--tidy NoVoidCastOfRandomize`. |
| [Handbook RTL lint exercise](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/README.ja.md) | Compare width, latch, implicit net and unconnected port examples with existing tools. Matching warning names alone cannot establish correctness. |
| [kirimasim-tests #45](https://github.com/kurochan001/kirimasim-tests/issues/45) | `KL-COV-002` explains why `(1 => 2, 3 => 4)` takes three samples. Check that separate transitions `(1 => 2), (3 => 4)` stay silent. |
| [kirimasim-tests #120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` distinguishes a static initializer calling `process::self()` from assignment in the running process. |
| [kirimasim-tests #165](https://github.com/kurochan001/kirimasim-tests/issues/165) | `KL-SVA-004` links an `assert final` action to the module variable it writes. Check both action branches and a display-only control. |
| [kirimasim-tests #174](https://github.com/kurochan001/kirimasim-tests/issues/174) | `KL-TB-002` checks the width of `exists()` displayed with `%b`. Consider `%0b` for one digit and check the required width for fixed-width output. |
| [kirimasim-tests #176](https://github.com/kurochan001/kirimasim-tests/issues/176) | `KL-TB-003` checks conditionals selecting unequal-length string literals for `%s`. `KL-COV-003` checks whether storing toggle counts and a save result can affect the measured hierarchy. Compare with a separate measurement scope. Statement coverage remains outside this check. |
| [UVM call site](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_random_seq.svh#L22) and [base class](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_base_seq.svh#L10-L13) | The wrapper checks the result in `must(tr.randomize() with {...})`. Avoid reporting a discarded result. |
| [DDR width extensions](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22) | Keep all 15 width extensions traceable even if they share a cause. A width extension alone does not establish a functional defect. |
| [Test that made no comparisons](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/docs/notes/m9-reader-test.ja.md#L59) | Flag a possible missing check on the comparison count. Treat an observed count of zero as separate runtime evidence. |

See [trials on pinned projects](EVALUATION.md) for measurements with the current CLI and outstanding questions.

- **Individual rules.** For small cases with known answers, check IDs, locations, causes, severities and counts. Fail on missing, extra or duplicate warnings and incorrect related locations. Review changes to test expectations separately from changes to the implementation.
- **Real projects.** For each pinned revision, top, set of defines and tool version, record analysis completion rate, true findings, false positives, unresolved cases, runtime and peak memory. Use reviewed findings with settled verdicts as the denominator for precision and applicable known faults as the denominator for detection rate. Report unreviewed counts, reasons for exclusions and any zero denominators.
- **Differential checks.** Test moved lines, multiple findings on one line, multiple instances, macros, configuration changes and corrupt reports. Rerun known faults to catch changes that silently lose diagnostics without adding any new findings.

## 8. Proposed integration with the kirima suite

| Consumer | What kirima-lint provides | Responsibility boundary |
|---|---|---|
| kirimasim / slang | Reproducible input configuration, original diagnostic IDs and locations | Preserve simulation verdicts. |
| [kirimasim-vscode](#vscode-plan) | Diagnostic ranges, related declarations, explanations and possible fixes | Avoid duplicating language diagnostics. Let users choose fixes. |
| kirimasim-regress | Static checks before execution, target configuration, differences and exit status | Distinguish a run skipped because of lint from a DUT failure. |
| kirima-db | References linking findings to design revisions and configurations | A warning at the same location as a runtime error does not establish causation. |
| kirimasim-formal tools / kirimasim-unr | Locations of antecedents and potentially missed points, assumptions and target configurations | Leave proof and exclusion approval to the responsible tools and reviewers. |
| [kirima-meta](https://github.com/kurochan001/kirima-meta/blob/0d5b9e7b44f2ceba1e527c74fd1367e5205b0d43/manifest.toml#L39-L46) | Listed in the manifest | This manifest revision disables builds and smoke tests. Pinning and integration checks remain pending. |

Provide only the information needed for AI review. Keep diagnostics, hypotheses about causes and verification results distinct. After accepting a fix, rerun lint with the same configuration and run the relevant functional tests. Identify changes that pass solely because of relaxed expectations or additional waivers.

## 9. Current decisions and open questions

kirima-lint uses the same [license](../LICENSE) as [kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/LICENSE) (`Apache-2.0 WITH LLVM-exception`).

### Prototype decisions

The [rule notes](rules/README.md) record language versions, default checks, synthesis policy, exit codes and source position units. The prototype pins slang to `9ab65473` and runs explicitly requested slang-tidy checks against the same AST. New warnings and errors fail the gate. [Known debt and time-limited waivers](POLICY.md) use separate files. Incomplete analyses skip matching.

The prototype includes [TOML settings](CONFIG.md), mixed directory classification, [editor reports](EDITOR.md) and [SARIF export](SARIF.md).

### Open questions

Evaluate finer scope selection within a file, supported platforms, license requirements for redistributing dependencies, waiver approval procedures, schema compatibility across versions and acceptable false positive rates and runtime on real projects.
