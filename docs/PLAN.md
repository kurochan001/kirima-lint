# kirima-lint development plan

[日本語](PLAN.ja.md) · [README](../README.md)

**Draft 0.4 · 2026-12-30 · Development build available from source**

kirima-lint checks Verilog and SystemVerilog RTL intended for synthesis and SystemVerilog verification code. It flags code that compiles but may behave differently from what the author intended. See the [build instructions](../README.md) and [rule specifications](rules/README.md).

<a name="prototype-status"></a>

## Current implementation and next checks

| Phase | Available in this repository | Next checks |
|---|---|---|
| P0–P3 | Four initial rules, [decisions on 11 priority items](rules/README.md), [reproducible settings](CONFIG.md), [known debt and time-limited waivers](POLICY.md) | Check Linux and macOS build results and review existing entries against current fingerprints before a trial release |
| P1–P5 editor integration | [Bilingual fixtures and reference reader](EDITOR.md), [SARIF](SARIF.md) and mixed-project change previews | Run the [shared VS Code checks](#vscode-plan) for highlighting, declaration links, stale results, cancellation and rechecking |
| P4 | Opt-in UVM, SVA and coverage checks, [two reproducible public project trials](EVALUATION.md) | Both analyses completed and failed the gate on existing warnings. Review outstanding findings by rule. Defer item 29 until there is evidence for a specific environment |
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

**Out of scope.** The initial version will not implement synthesis, simulation, CDC/RDC analysis, timing analysis or formal proof. Actual comparison counts, assertion antecedent activations and the unreachability of missed coverage points require execution or proof. Automatic rewrites, blanket suppression without justification and sending source code to external AI services are also outside the initial scope.

## 2. Four diagnostics to try first

For each diagnostic, prepare a positive example, a control that should produce no warning and possible fixes for different intentions. Confirm the design intent before applying a fix.

### KL-RTL-001 Arithmetic right shift of a part-select from signed data

```systemverilog
module shift_example(input logic signed [15:0] sample,
                     output logic [7:0] a,
                     output logic signed [7:0] b);
  assign a = sample[7:0] >>> 1;
  assign b = $signed(sample[7:0]) >>> 1;
endmodule
```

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

Initially, restrict this rule to comparisons that directly control error reporting. Exclude two-state comparisons and paths where the analysis can establish that the code already checked for unknowns. The rule does not call for replacing every `!=` in RTL.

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

| Example | Warnings observed | What to try in kirima-lint |
|---|---|---|
| RTL shift | One `unsigned-arith-shift` | Trace the original declaration and explain how the part-select changes signedness. |
| Four-state comparison | None | Show a concrete input that bypasses error reporting. |
| Immediate assertion | None | Show that stimulus generation depends on evaluating the expression. |
| Inline constraint | Two `randomize-var-shadow` warnings, one on each side of `addr == addr`. None on the control. | Report one finding for the constraint and retain both operand locations and the outer declaration. |

This preliminary check helps prioritize the prototype. It covered neither slang-tidy nor simulation. Repeat it with the selected slang revision and options once pinned.

## 3. Architecture and existing tools

```mermaid
flowchart TD
    I["Sources, file lists and configuration"] --> S["Parse, type-check and elaborate with slang"]
    S --> D["Compilation diagnostics"]
    S --> A["Analyze drivers and control flow with slang"]
    S --> K["kirima-lint checks"]
    I --> T["Optionally run slang-tidy with the same configuration"]
    D --> M["Merge findings and retain origins and related locations"]
    A --> M
    K --> M
    T --> M
    M --> P["Apply profiles, known findings and exclusions"]
    P --> O["Terminal, JSON and SARIF"]
    O --> V["VS Code, regression, run database and AI review"]
```

- Initial candidates are C++, CMake and the [slang library](https://sv-lang.com/). Use the syntax tree to trace source locations and macro expansions, and the semantic AST to resolve types, names, parameters and hierarchy. Python is a candidate for tests and reporting. Try the minimal setup on Linux x86-64 and macOS arm64, then check the instructions on WSL2.
- Start by evaluating slang `9ab65473`, the revision [pinned by kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/cmake/Dependencies.cmake#L32-L45). Decide on dependencies in P1. The kirimasim build disables `SLANG_INCLUDE_TOOLS`, so check for `slang-tidy` separately. kirima-lint will have no dependency on the kirimasim executable.
- Inventory [slang diagnostics](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt) and [slang-tidy checks](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59). Run the pinned version to verify the conditions that enable each diagnostic and the defaults.
- Merge findings only when a rule mapping, configuration, target expression and source location establish a common cause. Preserve the original check names, messages and origins. Keep distinct expressions or causes separate even on the same line. When analysis is incomplete, record which checks could not run and why.

## 4. Candidate rules and scope

The [plan for common pitfalls](PITFALLS.md) maps 29 cases across these areas to existing diagnostics and controls. For example, if a variable has a declaration initializer and no later driver, check whether the author expected it to track signal changes. If it has another driver, examine how the initializer interacts with that driver.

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

## 5. Proposed usage and diagnostic format

### Inputs and profiles

Pin the source order, compilation units, language version, top, include search order, macros, parameters and libraries for each project. Record different configurations of the same file as separate analyses. The target languages are SystemVerilog (using IEEE 1800-2023 as the reference) and Verilog RTL. Accellera UVM 2020.3.2 is the proposed starting point for UVM evaluation.

| Profile | Scope | Default behavior |
|---|---|---|
| `rtl` | Modules intended for synthesis and their connections | Check synthesis policy, data widths, signedness, combinational logic and sequential logic. |
| `tb` | Testbenches, classes, constraints, UVM, SVA and coverage | Prioritize code that could hide verification failures. Omit synthesis restrictions. |
| `mixed` | DUT and verification environment elaborated together | Configure RTL, testbench, shared and external scopes. Identify unclassified scopes and apply only common checks there. |

Style checks are opt-in. Use external libraries for name resolution and tally findings inside them separately by default. Always report loading errors. For macros, use the invocation as the primary location and the definition as a related location.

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
- Proposed severity levels are `error`, `warning` and `advice`. Confidence levels are `high`, `medium` and `low`. Confidence reflects the strength of the evidence for the detection conditions. It does not estimate the likelihood of intent or harm. English and Japanese output should share IDs and verdicts and retain the evidence, related locations and steps to check each finding.
- The [JSON schema](../schemas/report.schema.json) also covers tool and ruleset versions, configuration, input identities and execution status. Tests compare results with [SARIF 2.1.0](SARIF.md).

### Locating a finding in the editor

- Resolve `path` relative to the selected workspace folder. Lines and UTF-8 byte columns start at 1. Include the start and exclude the end. A tab occupies one byte, a leading UTF-8 BOM occupies three bytes on line 1 and CRLF counts as one line break. Use only character boundaries. Convert both ends to the editor's UTF-16 offsets after verifying the source.
- Record the SHA-256 of each input byte sequence, including headers, in `inputs`. Use `configSha256` for the effective configuration. Follow the [serialization and verification procedure](EDITOR.md) to check the selected run against local files.
- If the configuration, inputs or range cannot be verified, keep the finding in the report and omit the editor mark and fix. Preserve the original coordinates for review.

### Known findings, waivers and exit codes

Following the [handbook's guidance on findings](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/docs/method/lint-and-waivers.ja.md), distinguish unresolved findings already acknowledged (`known-debt`) from narrowly scoped exceptions with a reviewed justification (`waived`).

1. Show all findings on the first run and output a proposed baseline separately. Adopt it after review. Even in differential mode, analyze the target configuration to catch new findings caused by dependency changes.
2. Match findings by ID, configuration, relative path and features of the declaration or expression. Moving a line alone should not create a new finding. Flag ambiguous matches for review. If a check fails or a rule is disabled, leave any resulting missing findings unresolved.
3. Require each waiver to specify the rule, scope, reason, reviewer and expiration date or condition for reassessment. Report expired waivers, changes to their targets and unused waivers. Prevent source directives from suppressing syntax errors or analysis failures.
4. `complete` indicates that the requested analysis finished. `clean` requires completion with zero findings before waivers. `gate` reports the outcome under the selected policy. A differential check can pass with `clean: false`. By default, any new `warning` or `error` fails the gate. An `advice` finding is informational. A partial report must carry `complete: false`, `clean: false` and `gate: "incomplete"`.

Proposed exit codes are 0 for a pass, 1 for a completed analysis that fails the policy, 2 for incomplete analysis due to configuration, input, syntax or elaboration problems, and 3 for an internal error or failure to run a requested external check. If several codes apply, use the first in the order 3, 2, 1, 0. Never report incomplete analysis as zero warnings.

## 6. Roadmap

Each phase advances when it meets its exit criteria. The current prototype implements a subset of this plan.

| Phase | Deliverables | Exit criteria |
|---|---|---|
| P0 Specification | First drafts of language scope, profiles, rule catalog, output schema and exit codes | Review when the four examples should and should not trigger findings, map them to existing diagnostics and agree on implementation scope. |
| P1 Analysis infrastructure | Pinned slang revision, CLI, file lists, diagnostic merging, text and JSON output, CI and the [VS Code prototype](#vscode-plan) | Analyze small RTL and testbench examples. Distinguish syntax errors, unresolved tops and failed external checks. Reproduce types and locations in English and Japanese. |
| P2 RTL and synthesis | `KL-RTL-001`, connection, width, signedness and latch checks, synthesis policy and a tidy integration prototype | Run controls covering parameter variations, intentional exceptions and duplicate reports of a common cause. Check the RTL in the teaching examples. |
| P3 Testbench and randomization | `KL-TB-001`, `KL-RAND-001`, `KL-RAND-002`, format checks, suppression and differential analysis | Verify positive and negative cases for all four examples, macro locations, waiver expiration and partial failures in CI. Consider a first trial release for users. |
| P4 UVM, SVA and coverage | Type-aware UVM checks, sampling and history advisories, coverage scope checks | Analyze pinned revisions of the UVM template and DDR. Document false positives, unsupported syntax and exceptions per rule where disclosure is permitted. |
| P5 External integration | JSON compatibility tests, SARIF, project-wide lint in VS Code, regress and kirima-db integration | Check samples with actual consumers. Unsupported versions, missing data and corrupt reports must never appear successful. Decide separately on registration with kirima-meta. |
| P6 AI assistance | Review output limited to evidence, related locations, verification steps and suggested fixes | Obtain the same diagnostics and verdict for identical inputs with or without AI. Use hidden cases to evaluate incorrect fixes, weakened checks and decisions to defer judgment. |
| P7 Advanced analysis | Prototypes for data flow, races between processes and path analysis for resets and objections | Show the basis and limits of each finding with minimal examples and counterexamples. Measure time, memory and false positives. Keep experimental rules off by default. |

<a name="vscode-plan"></a>

### VS Code integration from P1

[Verify saved reports](EDITOR.md)

kirima-lint owns the [report format](#lint-report) and the examples. The [kirimasim-vscode plan](https://github.com/kurochan001/kirimasim-vscode/blob/main/docs/lint.md) covers the editor, execution and user confirmation. The phase numbers below belong to kirima-lint.

| Phase | What the analyzer provides | How to check the integration |
|---|---|---|
| P1 | Saved JSON for the RTL and testbench prototypes in §2 with ranges, short messages, evidence and example values | Open a report manually. Check the underline, end-of-line summary, hover detail and Problems entry for each finding. |
| P2 | A reproducible configuration and `relatedLocations` for resolved declarations using the same coordinates | Opt in to lint on save. Follow the part-select to the declaration of `sample`. A late result after another edit must leave no stale marks. |
| P3 | `remedies` with the intent and side effects of each choice, plus `new`, `known-debt` and `waived` status | Preview a Quick Fix for the chosen X/Z policy. Cancel without editing, or confirm and rerun. Keep acknowledged findings and waivers distinct. |
| P5 | Project-wide reports by configuration and a separate lint outcome for regression runs | Compare the CLI and editor across multiple files. Keep incomplete analyses, policy failures and DUT test failures distinct. |

**Shared acceptance case.** Pin both revisions. Import the P1 sample reports, then repeat with fresh CLI output. Expect one `KL-TB-001` on `got != exp` in `check` and one `KL-RTL-001` on `sample[7:0]` in the assignment to `a`. Expect neither rule on the controls `check_known` and `b`. Repeat in both languages with Japanese text and an emoji in a comment before the expression, a BOM and CRLF. The same expressions must be marked exactly once.

### First implementation steps

- In P0, decide how to organize rule descriptions in `docs/rules/`, JSON definitions in `schemas/` and expected results in `tests/cases/`. Provide at least one positive, one negative and one boundary case for every rule.
- Prototype `KL-RTL-001` and `KL-TB-001` in P1. Use the first to enrich an existing diagnostic and the second to try a custom check. Route both through the same output format. Test the analysis infrastructure by collecting diagnostics separately from `Compilation` and `AnalysisManager`. Verify that the latter catches inferred latches and loop variable captures.
- In P2, prioritize widths at assignments and ports, signedness, drivers, latches and declaration initializers (items 01–09). In P3, prioritize discarded randomization results and loop variables in parallel processes (19–20). Record the decision and rationale for each before the trial release.
- Evaluate the remaining coding and portability checks (10–18 and 21–27) as opt-in checks. In P4, evaluate crosses that rely on random stimulus (28). Defer any general rule for behavior specific to a UVM implementation (29).
- Reproduce small examples locally before moving to external projects. Record the source and version of the UVM library and designs needed for tests. Obtain permission before incorporating external project sources.

## 7. Evaluation cases and acceptance criteria

| Input or evidence | What to evaluate |
|---|---|
| [Six paired examples and an explicit discard](PITFALLS.md#small-comparison-cases) | Recheck the diagnostic stage and count with the selected slang revision. Verify that a prior default assignment and a loop value copied before spawning a child process prevent false positives. |
| [Handbook RTL lint exercise](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/README.ja.md) | Compare width, latch, implicit net and unconnected port examples with existing tools. Matching warning names alone cannot establish correctness. |
| [kirimasim-tests #174](https://github.com/kurochan001/kirimasim-tests/issues/174) | Check the width of the associative array method `exists()` result displayed with `%b`. Consider `%0b` when a single digit is intended. Distinguish cases that require fixed width. |
| [kirimasim-tests #176](https://github.com/kurochan001/kirimasim-tests/issues/176) | Consider separate rules for a conditional expression selecting string literals of different lengths for `%s` and for measurement code that can affect its own coverage. |
| [UVM call site](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_random_seq.svh#L22) and [base class](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_base_seq.svh#L10-L13) | The wrapper checks the result in `must(tr.randomize() with {...})`. Avoid reporting a discarded result. |
| [DDR width extensions](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22) | Keep all 15 width extensions traceable even if they share a cause. A width extension alone does not establish a functional defect. |
| [Test that made no comparisons](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/docs/notes/m9-reader-test.ja.md#L59) | Flag a possible missing check on the comparison count. Treat an observed count of zero as separate runtime evidence. |

See [trials on pinned projects](EVALUATION.md) for initial results and open questions.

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
| kirima-meta | Version information, minimal checks and compatibility check procedures | Handle registration and baseline recording as separate tasks. |

Provide only the information needed for AI review. Keep diagnostics, hypotheses about causes and verification results distinct. After accepting a fix, rerun lint with the same configuration and run the relevant functional tests. Identify changes that pass solely because of relaxed expectations or additional waivers.

## 9. Decisions for P0

kirima-lint uses the same [license](../LICENSE) as [kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/LICENSE) (`Apache-2.0 WITH LLVM-exception`).

### Prototype decisions

The [rule notes](rules/README.md) record language versions, default checks, synthesis policy, exit codes and source position units. The prototype pins slang to `9ab65473` and runs explicitly requested slang-tidy checks against the same AST. New warnings and errors fail the gate. [Known debt and time-limited waivers](POLICY.md) use separate files. Incomplete analyses skip matching.

The prototype includes [TOML settings](CONFIG.md), mixed directory classification, [editor reports](EDITOR.md) and [SARIF export](SARIF.md).

### Open questions

Evaluate finer scope selection within a file, supported platforms, license requirements for redistributing dependencies, waiver approval procedures, schema compatibility across versions and acceptable false positive rates and runtime on real projects.
