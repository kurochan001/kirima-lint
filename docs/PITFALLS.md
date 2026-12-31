# Common pitfalls and available checks

[日本語](PITFALLS.ja.md) · [Development plan](PLAN.md) · [README](../README.md)

**Development build `0.1.0-dev` · 2027-01-01**  Items 01–29 identify cases related to the [first four rules](PLAN.md#2-four-diagnostics-to-try-first). For checks added since that review, see the [137-rule index](rules/README.md#rule-index) and [21 sample configurations](CONFIG.md#check-sets).

## Choosing checks

| Items | Current coverage | Selection |
|---|---|---|
| 01–09 | slang diagnostics, width and initializer evidence, incomplete assignments in implicit combinational logic | [Default `rtl` checks](rules/README.md#rtl-defaults) |
| 10–18 | Initializers and drivers, assignment order, X behavior and coding conventions | [`KL-RTL-004`–`010` and tidy](rules/README.md#rtl-options). Ordinary concatenations get `unsized-concat` by default |
| 19–20 | Unused randomization results and loop variable captures | Default in `tb`. Use `--tidy NoVoidCastOfRandomize` for explicit discards |
| 21–27 | Tasks, classes, wildcard comparisons, time scales and hierarchical references | [`KL-TB-004`–`009`](rules/README.md#tb-options). Item 25 needs `--time-order`. Items 26 and 27 share a rule |
| 28 | A subset of crosses driven solely by random values | [`--check KL-COV-001`](rules/README.md#coverage) |
| 29 | Deferred pending evidence specific to the environment | No general rule |

## Small comparison cases

We analyzed each module below in isolation with the defaults in `pyslang 12.3.0`. Add one syntax tree to a fresh `Compilation`, call `getRoot()` and collect `getAllDiagnostics()`. Then create an `AnalysisManager`, call `analyze(compilation)` and collect `getDiagnostics()`. For each control, change only the part indicated in the table and repeat.

```systemverilog
module clip(input logic [8:0] word, output logic [7:0] octet);
  assign octet = word;
endmodule

module hold(input logic en, d, output logic q);
  always_comb if (en) q = d;
endmodule

module snap(input logic a, b, output logic y);
  logic tmp = a ^ b; assign y = tmp;
endmodule

module gen;
  class packet; rand bit data; endclass
  packet p;
  initial begin p = new(); p.randomize(); end
endmodule

module launch;
  initial for (int k=0; k<3; k++) fork $display(k); join_none
endmodule

module choose(input logic s, a, b, output logic y);
  always_comb if (s) y = a; else y = b;
endmodule
```

| Example | Compilation | Subsequent analysis | Change for the control |
|---|---|---|---|
| 01 `clip` | 1 `width-trunc` | 0 | Use `word[7:0]` on the right |
| 08 `hold` | 0 | 1 `inferred-latch` | Use `always_comb begin q = 0; if (en) q = d; end` |
| 09 `snap` | 2 `static-init-value` | 0 | Replace `logic tmp` with `wire tmp` |
| 19 `gen` | 1 `unused-result` | 0 | Replace the call statement with `if (!p.randomize()) $fatal(1);` |
| 20 `launch` | 0 | 1 `fork-loop-var` | Use `begin automatic int n=k; fork $display(n); join_none end` as the loop body |
| 12 `choose` | 0 | 0 | Use `always_comb y = s ? a : b;` |

The table counts diagnostics from each pyslang API. All controls and the explicit discard `void'(p.randomize());` in `gen` returned zero at both stages.

### Results with the current CLI

We reran each module separately with the development CLI using slang `9ab65473`. We used `rtl` for `clip`, `hold`, `snap` and `choose`, and `tb` for `gen` and `launch`.

| Input | Result without optional checks | Exit code |
|---|---|---|
| `clip` and `hold` | One `slang/width-trunc` and one `slang/inferred-latch` respectively | 1 |
| `snap` | One `KL-RTL-002` combining two original diagnostics | 1 |
| `gen` and `launch` | One `slang/unused-result` and one `slang/fork-loop-var` respectively | 1 |
| `choose`, the explicit discard and all six controls above | No findings | 0 |

With `--tidy NoVoidCastOfRandomize` the explicit discard produces one advisory. Advice alone returns 0.

- Subsequent analysis caught `hold` and `launch`. Checks based only on an absent `else` or a `fork` inside a loop would also flag the controls.
- For `snap`, keep the locations of both `a` and `b`. Explain the availability of values at initialization separately from the fact that later changes do not update the variable.
- With `--check KL-RTL-006`, `choose` produces one advisory and the control stays quiet. For `s=X, a=1, b=0`, the `if` assigns 0 and the control assigns X. The designer decides which behavior matches the intended X policy.

## Checks and controls

The mappings below use the [diagnostics](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt), [analysis API](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/include/slang/analysis/AnalysisManager.h#L145-L155) and [slang-tidy checks](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59) listed in slang `9ab65473`. The tables also include conditions to check before broadening current coverage.

### P2 — RTL connections, types and drivers

| No. | What to check | Evidence and candidate diagnostics | Controls and limits |
|---|---|---|---|
| 01 | Assignment changes width | `width-trunc` / `width-expand` and widths before and after conversion | Exclude explicit slices from implicit truncation |
| 02 | Port connection changes width | `port-width-trunc` / `port-width-expand` and instance parameters | Elaborate the same module with matching and mismatched widths. Flag only the latter |
| 03 | Arithmetic or comparison changes signedness | `sign-conversion` / `sign-compare`, original operands and effective type | Compare with explicit casts to the same signedness. Route shifts after part-selects to `KL-RTL-001` |
| 04 | An undeclared name creates a net | `implicit-net` and the site that introduced it | Exclude declared nets. Preserve errors when implicit nets are forbidden |
| 05 | An output lacks a driver for some or all bits | Compare `undriven-port` / `partially-undriven-port` and driven ranges with and without `CheckUnused` | Account for child outputs. Leave unresolved black boxes undetermined |
| 06 | Internal logic drives an input port | `InputPortAssign` / `port-coercion`, effective port kind and write location | Distinguish writes to variables from additional drivers on resolved nets |
| 07 | Multiple sources drive the same part of a variable | `mixed-var-assigns` / `multiple-always-assigns` and overlapping ranges | Exclude disjoint fixed ranges, resolved tri-state nets and inactive generate branches |
| 08 | A combinational path lacks an assignment | `inferred-latch` and the uncovered path | Account for earlier defaults, fully assigned branches and intentional `always_latch` |
| 09 | A declaration initializer does not track signal changes | Check nonconstant references and later drivers alongside `static-init-value` / `static-init-order` | Exclude net declaration assignments and constants. Use 10 if there is another driver |

### P2 — Additional RTL and portability checks

| No. | What to check | Candidates and controls |
|---|---|---|
| 10 | Another source drives an initialized variable | Link the declaration to the `always_ff`, `always_comb`, `always_latch` or continuous assignment. Check synthesis policy and merge with 07 for the same driver pair |
| 11 | A variable reads its own value before assignment in `always_comb` | Check read and write order on the same variable. Exclude `y = 0; y = y ^ x;`. Defer analysis across paths to P7 |
| 12 | A four-state `if` condition hides X/Z | Show an input for two branches assigning the same output. Exclude two-state conditions and branches with identical values |
| 13 | `casex` masks unknowns | Compare with tidy's `NoCaseX`. Exclude plain `case` and check policy on intentional masks |
| 14 | A blocking assignment updates state in `always_ff` | Compare with tidy's `AlwaysFFBlocking`. Test a policy that exempts process-local temporaries |
| 15 | An input omits the net or variable kind | Show the effective kind and declaration. Exclude explicit `wire` / `var` and `inout` |
| 16 | An ascending packed range creates bit-order confusion | Show both bounds and the connected range direction. Exclude unpacked arrays and conventions that specify ascending order |
| 17 | A bit concatenation may be mistaken for an assignment pattern | Show where `{...}` boundaries differ from packed field widths. Exclude `'{...}`, ordinary vectors and cases supported only by matching element counts |
| 18 | A literal in a concatenation lacks a size | Compare `unsized-concat` on ordinary and streaming concatenations. Distinguish sized values and the single-bit `'0` form |

### P3 — Testbenches, classes and portability

| No. | What to check | Candidates and controls |
|---|---|---|
| 19 | A call discards the result of `randomize()` | Use `unused-result` for a bare call and optional `NoVoidCastOfRandomize` for an explicit discard. Exclude results passed to branches or checking functions. Use `KL-RAND-001` for dependency on an immediate assertion |
| 20 | A child of a `fork` directly reads the loop variable | Check `join_none` / `join_any` with `fork-loop-var` and resolved names. Exclude copies made per iteration before spawning and children that never use the variable |
| 21 | Concurrent calls share task arguments | Limit the check to module tasks with static lifetime. Exclude tasks without arguments, automatic tasks and class methods. Defer concurrency analysis to P7 |
| 22 | A derived method hides a nonvirtual base method | Show the inheritance chain and the handle type at the call. Exclude virtual overrides and constructors |
| 23 | A member access uses an unassigned class handle | Combine `unassigned-variable` with the access site. Avoid inferring null for initialized, unused or externally assignable handles |
| 24 | A comparison assumes symmetric X/Z handling in `==?` / `!=?` | Explain the right-hand mask. Exclude known two-state data with an intentional right-hand pattern. Keep separate from `!=` in `KL-TB-001` |
| 25 | Compilation order affects time units or precision | Compare the same delay under two configurations. Show the effective settings and their source. A missing local declaration alone is insufficient |
| 26 | A hierarchical `force` may target an unintended object | Show the resolved path. Exclude local targets and avoid inferring a missing release at runtime |
| 27 | A `force` path begins with the enclosing module name | Annotate 26 with resolution details. Do not suggest shortening the path without verifying the resulting target |

### P4 — Coverage and runtime behavior

| No. | What to check | Candidates and controls |
|---|---|---|
| 28 | Every axis of a cross relies on random stimulus alone | Explain seed dependence only when all drivers trace to the `$urandom` family. Exclude controllable axes, explicit bin selections and unresolved drivers. Use execution or proof to establish misses or unreachability |
| 29 | Connections to a `uvm_analysis_imp` constructed in `build_phase` | **Defer as a general rule.** Treat this as environment-specific compatibility information only after pinning the implementation and version and comparing sent and received counts while changing only the construction phase |

## Acceptance criteria

- **At least three cases per rule.** For a positive, a negative and a boundary case, pin the configuration, original diagnostics, merged count, primary and related locations and severity. Keep the check off by default if it produces false positives, misses or duplicates.
- **Separate causes.** Multiple reports of the same width conversion in 01 yield one finding. With a four-bit `v` and an eight-bit `y`, check `assign y = {v, 2};`. If both checks fire, retain the unsized operand (18) and assignment truncation (01) separately. Use `assign y = {v, 4'd2};` as the control.
- **Compare enabled and disabled runs.** Optional checks start disabled. Additional advice preserves the severity of existing warnings and errors. For example, if the analyzer reports mixed continuous and procedural assignments in 07 as an error, disabling the explanation must preserve that error. Fail the test if a failed analysis requested by the user becomes a pass.
- **P3 trial release.** Verify positive and negative cases for the first four rules in CI. For each of the 11 priority items (01–09 and 19–20), record a decision and rationale. Choose among reusing a diagnostic, enriching its explanation, implementing a custom check or deferring the item. Omit deferred checks from the list of supported features.
