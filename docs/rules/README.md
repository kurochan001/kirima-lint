# Rule reference and detection conditions

[日本語](README.ja.md) · [Plan](../PLAN.md) · [Cases](../../tests/cases/) · [JSON schema](../../schemas/report.schema.json)

[Open-source tools and approved uses](../OPEN_SOURCE_TOOLS.md)

The [illustrated guide to all 206 rules (Japanese)](guide/README.md) pairs each diagnostic ID with a diagram, a runnable example, a control and design trade-offs.

<a name="rule-index"></a>

## Selecting checks

Version `0.1.0-dev` defines 206 rule IDs. The CLI also reports slang diagnostics and any selected slang-tidy checks. Ranges below are inclusive. Supply one ID per `--check`.

The eight defaults include three RTL and five TB checks. In addition to the three synthesis checks, 195 checks can be selected individually, 68 for RTL and 127 for TB. See the [38 sample configurations](../CONFIG.md#check-sets) and [guide validation results](../EVALUATION.md#guide-checks).

| Checks | Rule IDs | How to enable |
|---|---|---|
| [RTL](#rtl-defaults) | `KL-RTL-001`–`003` | Default in `rtl` |
| [Comparisons and formats](#formats), [randomization](#kl-rand-001) | `KL-TB-001`–`003`, `KL-RAND-001`–`002` | Default in `tb` |
| [Synthesis policy](#rtl-defaults) | `KL-SYNTH-001`–`003` | `--synthesis portable` for RTL |
| [Additional RTL checks](#rtl-options) | `KL-RTL-004`–`011` | `--check` for RTL |
| [RTL design quality](#rtl-quality) | `KL-RTL-015`–`018` | `--check` for RTL or the [four-check configuration](../../examples/rtl-quality.toml) |
| [CDC and reconvergence](#cdc) | `KL-RTL-017` (also above), `019`, `020` | `--check` for RTL or the [CDC configuration](../../examples/cdc.toml) |
| [CDC synchronizer stages](#cdc-stages) | `KL-RTL-021`–`024` | `--check` for RTL or the [synchronizer configuration](../../examples/cdc-stages.toml) |
| [RTL updates and conditions](#rtl-behavior) | `KL-RTL-025`–`030` | `--check` for RTL or the [updates and conditions configuration](../../examples/rtl-behavior.toml) |
| [Additional testbench checks](#tb-options) | `KL-TB-004`–`009` | `--check` for TB. `008` requires [`--time-order`](#time-order) |
| [UVM](#uvm), [SVA](#sva), [coverage](#coverage) | `KL-UVM-001`–`002`, `KL-SVA-001`–`002`, `KL-COV-001` | `--check` for TB |
| [RTL cases from kirimasim-tests](#suite-pitfalls) | `KL-RTL-031`–`032` | `--check` for RTL or the [two-check configuration](../../examples/rtl-pitfalls.toml) |
| [Testbench cases from kirimasim-tests](#suite-pitfalls) | `KL-TB-010`–`012`, `KL-RAND-003`–`004`, `KL-SVA-003`–`004`, `KL-COV-002`–`003` | `--check` for TB or the [nine-check configuration](../../examples/tb-pitfalls.toml) |
| [UVM calls and conditions](#uvm-contracts) | `KL-UVM-004`–`009`, `KL-TB-013` | TB with `--check` or the [seven-check configuration](../../examples/uvm-contracts.toml) |
| [SVA assumptions and timing](#sva-formal) | `KL-SVA-005`–`012` | TB [seven-check configuration](../../examples/sva-formal.toml), separate opt-in for `012` |
| [UNR and coverage](#unr-coverage) | `KL-RTL-033`–`038`, `KL-COV-004`–`006` | [RTL](../../examples/rtl-unr.toml) or [TB](../../examples/tb-unr.toml) configuration, or individual `--check` |
| [DDR mutation tests](#ddr) | `KL-RTL-039`–`044`, `KL-TB-014`–`017` | [RTL](../../examples/rtl-ddr.toml) · [TB](../../examples/tb-ddr.toml) |
| [UVM template](#template) | `KL-RTL-045`–`050`, `KL-COV-007`–`008`, `KL-TB-018` | [RTL](../../examples/rtl-template.toml) · [Accounting](../../examples/tb-template.toml) · [0.7.4 only](../../examples/tb-template-074.toml) |
| [Kirima UVM](#kirima-uvm) | `KL-UVM-010`–`021` | TB `--check` or [twelve-check configuration](../../examples/tb-kirima-uvm.toml) |
| [Bit dependencies and consecutive requests](#series-verification) | `KL-RTL-051`–`052` | [RTL](../../examples/rtl-series.toml) |
| [Verification and run control](#series-verification) | `KL-COV-009`–`010`, `KL-SVA-013`–`016`, `KL-TB-019`–`020` | [TB](../../examples/tb-series.toml) |
| [Inactive verification code](#runtime) | `KL-TB-026`–`028`, `KL-RAND-005`, `KL-SVA-017`, `KL-COV-011` | `--check` for TB or the [six-check sample](../../examples/tb-runtime.toml) |
| [AMS bridge](#series-verification) | `KL-AMS-001` | [TB for AMS](../../examples/tb-ams.toml) |
| [Carry loss and high impedance](#verification) | `KL-RTL-053`–`054` | [RTL](../../examples/rtl-verification.toml) |
| [Races, file I/O, timing, streams and UVM](#verification) | `KL-TB-021`–`025`, `KL-UVM-022`–`024` | [TB](../../examples/tb-verification.toml) |
| [RISC-V interrupts](#soc) | `KL-RTL-055`, `KL-RTL-057` | [RTL](../../examples/rtl-riscv.toml) |
| [Mux non-convergence](#soc) | `KL-RTL-056` | [kirimasim 0.7.5 VM](../../examples/rtl-kirimasim-075.toml) |
| [CV-X-IF and bus monitoring](#soc) | `KL-TB-029`–`030`, `KL-SVA-018` | [TB](../../examples/tb-riscv.toml) |
| [Order, partial loops, reevaluation and reset](#handbook) | `KL-RTL-058`–`062` | [RTL](../../examples/rtl-handbook.toml) |
| [X, configuration changes and reset covers](#handbook) | `KL-TB-031`–`032`, `KL-COV-012` | [TB](../../examples/tb-handbook.toml) |
| [Assertions that a tool gets wrong](#handbook) | `KL-SVA-019`, `KL-SVA-020` | [Verilator](../../examples/tb-verilator.toml), [Yosys](../../examples/tb-yosys.toml) |
| [Stream alignment](#semantics) | `KL-RTL-063` | [RTL](../../examples/rtl-semantics.toml) |
| [Initialization, ordering, delays, constraints and pending responses](#semantics) | `KL-TB-033`–`040`, `KL-RAND-006`, `KL-SVA-021` | [TB](../../examples/tb-semantics.toml) |
| [Later assignments, untyped parameters and tool differences](#suite-findings) | `KL-RTL-066`–`069` | [RTL](../../examples/rtl-suite.toml) |
| [Termination, missed events, synchronous drives, casts and tool differences](#suite-findings) | `KL-TB-047`–`053` | [TB](../../examples/tb-suite.toml) |
| [UVM library behavior from kirimasim-uvm-tests](#uvm-suite) | `KL-TB-054`, `KL-UVM-025`–`030` | TB with `--check` or the [seven-check configuration](../../examples/tb-uvm-suite.toml) |
| [Changes missed during a delay and shared loop variables](#issues) | `KL-RTL-064`–`065` | [RTL](../../examples/rtl-issues.toml) |
| [Arguments, members, constraints, bins and pass actions](#issues) | `KL-TB-041`–`046`, `KL-RAND-007`–`010`, `KL-COV-013`, `KL-SVA-022`–`023` | [TB](../../examples/tb-issues.toml) |
| [Inverted width and constants beyond 32 bits](#constant) | `KL-RTL-070`–`071` | [RTL](../../examples/rtl-constant.toml) |
| [X in an `inside` set](#constant) | `KL-TB-055` | [TB](../../examples/tb-constant.toml) |
| [Experimental checks](#experiments) | `KL-RTL-012`–`014`, `KL-UVM-003` | `--check` for the respective RTL or TB scope |

In `mixed` mode, combine RTL and TB checks according to the [directory roles](../CONFIG.md). Only `tb` supports `--time-order`. Numbers 01–29 in the [pitfall list](../PITFALLS.md) identify examples. One rule can cover several examples.

## Shared decisions

- Default to SystemVerilog 2023. Select Verilog 2005 or SystemVerilog 2017 explicitly. The default profile is `rtl`. Use `tb` for verification checks. Unclassified input in `mixed` receives only common analysis.
- The four initial rules (`KL-RTL-001`, `KL-TB-001`, `KL-RAND-001` and `KL-RAND-002`) produce warnings. The format checks `KL-TB-002` and `KL-TB-003` give advice. English and Japanese share verdicts and positions. Lines and UTF-8 byte columns start at one with exclusive ends. See [macro argument mapping](../EDITOR.md) for the limits on navigation.
- New warnings or errors fail the gate. Exit with 0 on success, 1 on completed policy failure, 2 on configuration, input, syntax or elaboration failure, and 3 on internal or requested external check failure. The highest applicable code wins. Incomplete runs set both `complete` and `clean` to false.
- Analyze each example as a separate top. Check for extra findings, location changes and misses. Add standard clause numbers after verification.

## KL-RTL-001

[Illustrated example and control (Japanese)](guide/KL-RTL-001.md)

Highlight the part-select when it turns a signed integral value into the unsigned left operand of `>>>`. Retain the declaration and select locations. Merge `unsigned-arith-shift` for that operation. Exclude signed casts after selection and logical shifts. Keep only the compiler diagnostic if the original value is unsigned. With a low byte of 0x80, check whether 0x40 or 0xc0 is intended.

![Shifting an unsigned slice of 8'h80 gives 8'h40. Casting it to signed before shifting gives 8'hc0.](../images/signed-shift.svg)

[Trigger and control in the shift fixture](../../tests/editor/rtl/shift.sv)

## KL-TB-001

[Illustrated example and control (Japanese)](guide/KL-TB-001.md)

Flag `!=` with a four-state integral operand when it forms the entire condition of an `if` directly calling `$error` or `$fatal` on true. Exclude two-state pairs, `!==` and combined conditions with unknown checks. Test both operands with `$isunknown` to reject all X/Z values. Consider `!==` to accept identical X/Z bits. Exclude direct enclosing branches that prove all four-state operands known. Do not infer this from a partial select or across intervening writes.

An immediately preceding `if ($isunknown({got, exp})) return;` also establishes that both operands are known on fallthrough. An intervening statement, an assignment or increment in the condition, or a call with unknown effects invalidates the proof. In the [counterexample](../../tests/cases/guard_write.sv), a function writes X to `got` through a `ref` argument after the check, so the comparison is reported. User function purity remains unproven.

## KL-RAND-001

[Illustrated example and control (Japanese)](guide/KL-RAND-001.md)

Flag built-in `randomize()` calls in immediate assert conditions. Skipping expression evaluation can remove stimulus. Exclude checks on saved results and calls confined to action blocks. Distinguish retry from termination on failure.

## KL-RAND-002

[Illustrated example and control (Japanese)](guide/KL-RAND-002.md)

Flag inline equality constraints where both names resolve to the same member and shadow a same-named declaration at the call site. Keep both operands and both declarations. Merge paired `randomize-var-shadow` diagnostics. Exclude distinct references using `local::` and cases without an outer declaration. Recheck satisfiability after a change.

<a name="rtl-defaults"></a>

## Priority RTL checks (01–09)

Items 01–08 of the [plan](../PITFALLS.md) primarily reuse the pinned slang diagnostics. For 01 and 02, the JSON evidence records `fromWidth` and `toWidth` at implicit conversions. Items 03–08 cover signed comparisons and conversions, implicit nets, undriven output ranges, input assignment errors or net port coercion, conflicting drivers and assignment paths in `always_comb`. For 05, the RTL profile enables both `CheckUnused` and `CheckInstanceDrivers`. Errors that prevent analysis, such as assignment to an input variable, return 2.

Mixed runs that select RTL also check output drivers per instance. The file containing the port declaration determines the role. In the [controls](../../tests/test_mixed.py), `undriven-port-instance` identifies only the instance with an inactive `generate` branch. The RTL output with uncovered bits triggers `partially-undriven-port`. A port without any driver across the design keeps the common `undriven-port` diagnostic in every role.

`instances` records the elaborated paths the tool could identify. Widths before and after conversion distinguish port diagnostics at one source site. The original slang count (`slangCoalesceCount`) can differ from the number of paths including reused bodies. Some diagnostics lack information to recover every affected instance.

- **[KL-RTL-002](guide/KL-RTL-002.md) (09)** enriches `static-init-value` for integral variables in modules and active generate blocks when no driver beyond the initializer is found. Group the references by initializer and preserve the original diagnostics. Exclude constants, nets and procedural locals.
- **[KL-RTL-003](guide/KL-RTL-003.md) (08)** flags partially assigned values in `always @*` and `always @(*)` using slang's data-flow analysis. Loops with constant bounds are followed even if the index is declared outside the loop. The index itself is not reported if the whole design uses it only inside `for` loops that first set it. Exclude explicit clocks, assignments that cover all paths through defaults and `always_latch`.
- **Opt-in synthesis policy.** Use `--profile rtl --synthesis portable` to flag procedural delays ([`KL-SYNTH-001`](guide/KL-SYNTH-001.md)), dynamic array or class allocations ([`KL-SYNTH-002`](guide/KL-SYNTH-002.md)) and common file operations ([`KL-SYNTH-003`](guide/KL-SYNTH-003.md)) directly inside RTL processes. This policy makes no blanket decision about event controls or memory initialization. It does not follow calls into tasks.

### Checked inputs

Running the four [RTL lint exercises](https://github.com/kurochan001/lsi-verification-handbook/tree/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/fixtures) separately with `--profile rtl` identified one finding each for truncation, an implicit net, a latch and an unconnected input port. All four analyses completed and returned 1. The [RTL regression suite](../../tests/test_rtl.py) includes additional boundary cases.

## Priority TB checks (19–20)

- **19**  Use slang's `unused-result` for a bare `randomize()` call and opt into `--tidy NoVoidCastOfRandomize` for an explicit discard. Passing the result to a function counts as use. `KL-RAND-002` also groups a `tautological-self-compare` at the same operator with the two shadow warnings.
- **20**  Reuse `fork-loop-var` from flow analysis. The [regression suite](../../tests/test_tb.py) exercises child processes that refer to a loop variable with `join_none` and `join_any`, a copy into an automatic variable before launch and a regular `join`.

<a name="formats"></a>

## Comparison examples and display formats

For two distinct simple names of equal width (1–32 bits), `KL-TB-001` shows operand values producing X in the message and `evidence.example`. It keeps known operands free of X. The pair illustrates the operator. Reachability in a particular test needs separate evidence.

The `tb` profile uses slang's format parser for literal formats in `$display`, `$write`, `$fdisplay`, `$fwrite` and `$sformatf`. Both checks give advice for default widths and link to the original specifier including escapes and line continuations. For example, `%b` spelled as `\045\142` spans eight bytes. [Range tests](../../tests/test_editor.py) check both the argument and the format.

- **[KL-TB-002](guide/KL-TB-002.md)**  Passing an associative array's `exists()` directly to `%b` displays the full width of int. Consider `%0b` for one digit or specify an intended fixed width. Exclude user-defined methods with the same name and explicit one-bit casts.
- **[KL-TB-003](guide/KL-TB-003.md)**  Check padding when a conditional expression passed to `%s` gives unequal string literals a common packed width. Convert both branches to `string` to preserve lengths. Exclude equal lengths, constant selections and string-typed results.

<a name="rtl-options"></a>

## Optional RTL checks (10–18)

For example, use `--profile rtl --check KL-RTL-004 --check KL-RTL-005`. These checks give advice. Existing compiler warnings and errors retain their severity. The [tests](../../tests/test_optional.py) compare default and opt-in behavior.

| Item | Option | Scope and exclusions |
|---|---|---|
| 10 | [`--check KL-RTL-004`](guide/KL-RTL-004.md) | Link declaration initializers on integral variables including outputs to drivers in `always_ff`, `always_comb` and `always_latch`. Retain compiler diagnostics for conflicts with continuous assignments |
| 11 | [`--check KL-RTL-005`](guide/KL-RTL-005.md) | Reads of a target before a default assignment in a straight-line prefix of `always_comb`. Stop at branches and partial writes |
| 12 | [`--check KL-RTL-006`](guide/KL-RTL-006.md) | An `always_comb` body consisting of an `if/else` with a one-bit four-state selector assigning two distinct signals to the same variable. Show an example for X |
| 13 | `--tidy NoCaseX` | Flag `casex`. Exclude normal `case` |
| 14 | `--tidy AlwaysFFBlocking` | Blocking assignments inside `always_ff`. Exclude process-local temporaries |
| 15 | [`--check KL-RTL-007`](guide/KL-RTL-007.md) | Report omitted kind and resolved kind once per explicit ANSI input header. Group subsequent inherited names |
| 16 | [`--check KL-RTL-008`](guide/KL-RTL-008.md) | Opposite index directions in direct assignments of equal-width packed vectors. Exclude selects, matching directions and unpacked arrays |
| 17 | [`--check KL-RTL-009`](guide/KL-RTL-009.md) | Concatenation assigned to a packed struct with matching total width and count but mismatched field boundaries. Exclude assignment patterns |
| 18 | [`--check KL-RTL-010`](guide/KL-RTL-010.md) | Direct unsized integer literals in streaming concatenations. Ordinary concatenations use the default `unsized-concat` diagnostic. Exclude sized literals and `'0` |

**[KL-RTL-011](guide/KL-RTL-011.md) (optional comparison widths)**  Use `--check KL-RTL-011` for an explicitly sized unsigned literal implicitly extended to match the other operand in an equality, inequality or relational comparison. Exclude signed, unknown, unsized and explicitly cast values. A width difference alone does not establish a functional bug. See the [DDR control experiment](../EVALUATION.md).

<a name="rtl-quality"></a>

## RTL design quality (opt-in)

[STARC's public guide overview](https://www.starc.jp/bookstore/rtldsg/) highlights clock design, transfers across clocks and IP reuse. These topics informed four independent kirima-lint checks. The IDs, conditions, messages and examples are original to this project. These checks do not establish STARC compliance.

Each rule produces one advisory on the [example design](../../examples/rtl-quality.sv). Add the desired IDs to `optionalChecks` in an existing configuration. Set `rtlDirs` in `mixed` mode.

| Rule | Highlight in the example | Review question |
|---|---|---|
| [`KL-RTL-015`](guide/KL-RTL-015.md) | `gated` in `posedge gated` | A rising `enable` while `clk` is high creates a rising edge without a clock transition. Would a clock enable or dedicated cell be appropriate? |
| [`KL-RTL-016`](guide/KL-RTL-016.md) | `rst_n` in `posedge rst_n` | After a transition from 0 to 1, `if (!rst_n)` is false. Does the event match the intended reset polarity? |
| [`KL-RTL-017` (multi-bit CDC)](#cdc) | `stage` in `result <= stage` | What guarantees that `other_clk` captures all eight bits of the word written on `clk` together? |
| [`KL-RTL-018`](guide/KL-RTL-018.md) | `stop` in `u_rx(stop, start, accept)` | The first two names reverse the formal order. If intentional, would `.start(stop), .stop(start)` make the wiring clearer? |

### Detection boundaries and controls

The first three rules inspect `always_ff` or `always` processes directly inside a module and signals local to that module. They work independently of clock and reset naming conventions.

- **015** checks a one-bit edge expression or a single continuous driver of the edge signal, including a net declaration assignment. It recognizes bitwise operators, logical AND/OR and ternary selection on distinct one-bit signals. For `always`, the data path must be a single nonblocking assignment. Simple wires, inversion, operations with constants and the internals of clock cells are outside the check. The rule cannot establish whether a glitch occurs.
- **016** compares two edge events with a leading `if/else`. The guard can be a signal, its inversion with `!` or `~`, or a comparison with a known one-bit constant using `==` or `!=`. The true branch assigns known constants. The false branch must assign another signal to at least one of those same variables. Both branches must use simple whole-variable nonblocking assignments. Synchronous resets, compound guards and X/Z reset values are excluded.
- **017** checks two processes on distinct clock signals that directly transfer whole values of equal width (at least two bits) using nonblocking assignments. A block may also update other signals. The rule examines each transfer that always runs and whose target no other statement writes. An optional asynchronous reset must assign a known constant to the same target. Single-bit synchronizers, conditional data transfers and part-selects are excluded. Distinct signals may share a clock source. The rule cannot prove clock independence or CDC safety.
- **018** reports one finding per pair of matching input types where each positional signal has the other port's name. It excludes named connections, expressions, instance arrays and unrelated naming differences.

See the [regression tests](../../tests/test_quality.py) for triggers and controls. Relevant [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) clauses are 9.2.2.4 and 9.4.2 (sequential processes and event controls), 10.4.2 (nonblocking assignments) and 23.3.2.1 (ordered port connections). Review each advisory against the design intent.

<a name="cdc"></a>

## CDC and reconvergence (opt-in)

A **clock domain crossing (CDC)** carries a signal from a circuit clocked by one clock into a circuit clocked by another. If their relative timing is unconstrained, the receiving flip-flop (FF) may sample during a transition. Its output can briefly remain unstable (**metastability**). A **synchronizer** uses successive FFs to give the first stage time to settle. Separate synchronizers may deliver updates on different cycles.

| Rule | Structure | Review question |
|---|---|---|
| [`KL-RTL-017`](guide/KL-RTL-017.md) | Multi-bit CDC, direct bus transfer | Do all bits belong to the same word? |
| [`KL-RTL-019`](guide/KL-RTL-019.md) | Single-source reconvergence | Can one synchronized output feed both uses? |
| [`KL-RTL-020`](guide/KL-RTL-020.md) | Multi-source reconvergence | Is the condition still correct if one update arrives a cycle late? |

Run the [CDC configuration](../../examples/cdc.toml) on the [example design](../../examples/cdc.sv) to see all three. Select a rule individually with an option such as `--check KL-RTL-019`.

```sh
build/kirima-lint --config examples/cdc.toml examples/cdc.sv
```

The lower two rows share the same `req → a1 → a2` path in the example. Trace the other path back to its source. It starts at `req` again for 019 and at a separate register, `ok`, for 020.

![017 transfers an 8-bit bus directly. 019 merges two independent copies of req with XOR. 020 merges independently synchronized req and ok with AND.](../images/cdc-paths.svg)

### 017 · Directly sampling a bus

```text
posedge src_clk           posedge dst_clk
[FF word_in] -- 8 bit --> [FF word_out]
```

When `word_in` changes from `8'h03` to `8'h04`, three low bits change together. The receiver could see a mixture such as `8'h07`. This is a data **coherency** risk. Check how long the sender holds the data stable and when the receiver consumes it. The [direct transfer criteria](#rtl-quality) describe the assignments this rule covers.

### 019 · Two paths from one source

```text
posedge src_clk         posedge dst_clk
[FF req] ---------+---> [FF a1] -> [FF a2] --+
                  |                          +-> [^]
                  +---> [FF b1] -> [FF b2] --+
```

**Reconvergence** occurs when receiving logic combines independently synchronized signals. If `a1` and `b1` capture a change of `req` on different clock edges, `a2 ^ b2` can briefly become 1. Fanout after one synchronizer has a shared first stage and produces no `019` advisory.

### 020 · Paths from distinct sources

```text
posedge src_clk         posedge dst_clk
[FF req] -------------> [FF a1] -> [FF a2] --+
                                             +-> [&&]
[FF ok] --------------> [FF c1] -> [FF c2] --+
```

Suppose `(req, ok)` changes from `(0, 1)` to `(1, 0)` at the sender. If the new `req` arrives first, the receiver may temporarily see `(1, 1)` and assert `a2 && c2`. The rule also covers distinct bits of one bus synchronized separately and then combined. Consider whether the sender can encode the condition in one bit or the receiver can identify valid combinations.

### Reading the diagrams and interpreting findings

- In text output, `[FF name]` denotes a register and `[+1 FF]` represents one omitted intermediate stage. The final `[^]` or `[&&]` identifies the actual operator. The primary location is the sampled signal for `017` and the join operator for `019` and `020`. JSON and SARIF carry clock and path information in `evidence`.
- `019` and `020` follow whole-variable nonblocking assignments, including the source registers, in module-level `always_ff` and `always` blocks. They accept straight-line assignment lists and simple asynchronous resets to known constants. A fixed bit of a source register can also feed the first stage.
- The sources must share a clock and edge. Both receiving paths must use the same edge of a common, distinct clock. Each path needs at least two one-bit FFs with independent first stages. The rules check outputs combined directly by bitwise operators, `&&`, `||` or comparisons. Each operand may have one `!` or `~` inversion. For `020`, a one-bit local signal may also mask one of the two outputs through a single AND or OR, as in `(en & a2) && b2`. Joins with masks on both sides are excluded because they often select one of the two signals.
- The trace stops at module boundaries, input ports with unknown launch clocks, packed shift registers and intervening logic beyond those inversions. Different clock signals can have a common origin. The rules cannot establish phase relationships, the occurrence of metastability or protocol safety.

See the [regression tests](../../tests/test_cdc.py) for triggers and controls. The language constructs follow [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) clauses 9.2.2.4, 9.4.2 and 10.4.2. Background reading includes [the University of Washington lecture on synchronization and data incoherence](https://courses.cs.washington.edu/courses/cse371/24sp/lectures/13/EECSE371-Sp24-13-CDC.pdf#page=20) and [Clock Domain Crossing, Figure 10 on reconvergence](https://www.eecg.utoronto.ca/~pc/courses/532/2015/handouts/cdc_wp.pdf#page=8).

<a name="cdc-stages"></a>

## CDC synchronizer stages (opt-in)

These checks follow source and destination clocks as in [CDC and reconvergence](#cdc), then examine the logic around the first receiving FF. Run the [configuration](../../examples/cdc-stages.toml) with the [example design](../../examples/cdc-stages.sv) for one advisory per rule.

```sh
build/kirima-lint --config examples/cdc-stages.toml examples/cdc-stages.sv
```

| Rule | Structure | Review question |
|---|---|---|
| [`KL-RTL-021`](guide/KL-RTL-021.md) | First-stage fanout | Could multiple FFs sample the first stage before it settles? Can the signal branch after a shared second stage? |
| [`KL-RTL-022`](guide/KL-RTL-022.md) | Logic between stages | Can the operation move after synchronization to leave more time for the first stage to settle? |
| [`KL-RTL-023`](guide/KL-RTL-023.md) | Opposite sampling edges | Is there enough time between the two edges given the clock duty cycle? |
| [`KL-RTL-024`](guide/KL-RTL-024.md) | Logic just before the first stage | Could unequal arrival times produce a pulse? Can the source register the result? |

**021** has a single receiving first stage. In the `019` diagram, the signal branches earlier and feeds two first stages. Here the rule reports once per first stage driving multiple registers directly on the same edge, regardless of whether those outputs reconverge.

```text
posedge src_clk -> posedge dst_clk
[FF req] -> [FF shared_ff] --+-> [FF copy_a]
                             +-> [FF copy_b]
```

**022** covers an operation on a first-stage output sampled by the next register on the same clock edge. The example flags `raw & en`. Applying the enable after the second stage stays silent.

```text
posedge src_clk -> posedge dst_clk
[FF req] -> [FF raw] -> [raw & en] -> [FF filtered]
```

**023** flags a direct copy from the first stage on the opposite edge of the same receiving clock. Some designs use both edges intentionally. The rule cannot establish a timing violation.

```text
posedge src_clk -> posedge dst_clk -> negedge dst_clk
[FF ok] -> [FF rising] -> [FF half_cycle]
```

**024** follows two distinct registers on the same source clock and edge through logic into at least two destination stages. Registering the result at the source removes this pattern.

```text
posedge src_clk -> posedge dst_clk
([FF req] && [FF ok]) -> [FF first] -> [FF combined]
```

These checks follow one-bit FFs and simple nonblocking assignments in module-level blocks. A fixed bit of a source register can also feed `021` through `023`. Both `022` and `024` recognize bitwise operators, `&&` and `||` on distinct one-bit signals inline or through one continuous driver. Rule `022` also handles `!` and `~`. The checks cannot infer an external input's launch clock, physical routing, actual settling time or the occurrence of glitches.

<a name="rtl-behavior"></a>

## RTL updates and conditions (opt-in)

The [configuration](../../examples/rtl-behavior.toml) and [example design](../../examples/rtl-behavior.sv) produce five advisories and one warning. When `028` and `slang/int-bool-conv` identify the same location, one warning retains the original diagnostic in the JSON field `originalDiagnostics`. The example exits with 1 with or without these options.

```sh
build/kirima-lint --config examples/rtl-behavior.toml examples/rtl-behavior.sv
```

| Rule | What to check in the example | Detection and controls |
|---|---|---|
| [`KL-RTL-025`](guide/KL-RTL-025.md) | `q <= e;` follows `q <= d;`, so the last value comes from `e` | Repeated whole-variable nonblocking writes in a straight-line clocked block. Stops at a branch, partial write or delay. |
| [`KL-RTL-026`](guide/KL-RTL-026.md) | The asynchronous branch loads a potentially changing value with `r <= seed;` | A matching asynchronous edge and guard load a distinct signal into the same target as the normal branch. Excludes constant resets, synchronous resets and self-holds. |
| [`KL-RTL-027`](guide/KL-RTL-027.md) | A change in `e` alone cannot wake `always @(sel or d)` | Compares a level-sensitive list against a blocking assignment or an `if/else` writing the same target. Skips edges, `@*`, calls and triggers unrelated to all reads. |
| [`KL-RTL-028`](guide/KL-RTL-028.md) | For `flags = 8'h01`, `if (~flags)` is true and `if (!flags)` is false | The entire `if` condition is a bitwise complement of a multi-bit signal. Excludes one-bit inputs, logical negation and explicit comparisons. |
| [`KL-RTL-029`](guide/KL-RTL-029.md) | `if (d == 1'bx)` cannot confirm that `d` is X | The entire `if` condition compares a signal against an X/Z literal with `==` or `!=`. Consider `===` for an exact match or `$isunknown` to detect any unknown bit. |
| [`KL-RTL-030`](guide/KL-RTL-030.md) | The two-bit index in `flags[index]` cannot select positions 4 through 7 | Checks a packed vector with lowest index 0 and a simple unsigned index signal. Excludes constants, signed indices, computed expressions and sufficient widths. Partial use may be deliberate. |

See the [regression tests](../../tests/test_rtl_behavior.py) for triggers and controls. Relevant [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) clauses are 4.6 and 10.4.2 (update order), 9.2.2.4 and 9.4.2 (sequential logic and events), 11.4, 11.5.1 and 12.4 (operators, bit selection and conditions). For synchronizer design background see [Clock Domain Crossings in the FPGA World](https://research.ssl.berkeley.edu/~teq/research/Clock%20Domain%20Crossings%20in%20the%20FPGA%20World.pdf#page=6).

<a name="tb-options"></a>

## Optional TB checks (21–27)

Use `--profile tb --check KL-TB-004` and the IDs below. These advisories flag static evidence. Actual failures require runtime evidence.

| Item | ID | Scope and exclusions |
|---|---|---|
| 21 | [`KL-TB-004`](guide/KL-TB-004.md) | Direct calls from separate branches of one `fork` to a static module task with arguments. Exclude argument-free tasks, automatic tasks, sequential calls and class methods |
| 22 | [`KL-TB-005`](guide/KL-TB-005.md) | Non-virtual call on an automatic base handle initialized from an immediate subclass. Show both the hidden method and the resolved target |
| 23 | [`KL-TB-006`](guide/KL-TB-006.md) | Member use through an uninitialized automatic local with `unassigned-variable` from flow analysis. Exclude module variables assignable from outside |
| 24 | [`KL-TB-007`](guide/KL-TB-007.md) | An X/Z literal on the left of `==?` or `!=?` and a named signal or argument on the right. Exclude right-hand wildcard patterns |
| 25 | [`KL-TB-008`](guide/KL-TB-008.md) | An effective time scale changes for the same delay in a second source order. Supply the file list described below |
| 26–27 | [`KL-TB-009`](guide/KL-TB-009.md) | Simple hierarchical `force` across module boundaries. Show the resolved target and whether the prefix matches the enclosing module name. Exclude local targets and avoid suggesting prefix removal |

<a name="time-order"></a>

### Comparing time scales

For example, the first two files each set a different timescale directive and the last module contains `#1`.

```sh
printf '%s\n' b.sv a.sv test.sv > alternate.f
build/kirima-lint --profile tb --single-unit a.sv b.sv test.sv --time-order alternate.f --format json
```

`--time-order` enables `KL-TB-008`. Supply the same files in another order, relative to the list. Both runs use the original compilation options. Compare unitless numeric literal delays at the same site and instance in both analyses. Skip zero, explicit units, computed delays and ambiguous matches. See `timingComparison` for site and match counts. Related locations include immediately preceding directives when available. Failure of either analysis makes the report incomplete. Warnings specific to the alternate run are excluded from the primary report.

<a name="uvm"></a>

## UVM results (opt-in)

Use `--profile tb --check KL-UVM-001 --check KL-UVM-002`. These checks resolve the declaring package, class, method, arguments and one-bit return type. A bare call groups the original `unused-result` into one warning. An explicit `void'` cast triggers advice. Branches, assignments and results passed to another function are excluded.

- **[KL-UVM-001](guide/KL-UVM-001.md)**  For a discarded `uvm_pkg::uvm_config_db#(T)::get` result, check whether the configuration is mandatory and how a missing setting is handled.
- **[KL-UVM-002](guide/KL-UVM-002.md)**  For a discarded `uvm_pkg::uvm_object::compare` result, check how a mismatch reaches the test verdict, including custom reporting. The check cannot establish runtime comparison counts or actual misses.

In addition to [tests with stand-in declarations](../../tests/test_uvm.py), both checks ran against Accellera UVM 2020.3.2 with bare calls, explicit discards and conditional checks. The [two pinned projects](../EVALUATION.md) produced no additional project findings and one advisory each for an explicit discard in the external `uvm_sequencer_base.svh`. Whether the setting is mandatory remains open.

<a name="sva"></a>

## SVA sampling (opt-in)

Use `--profile tb --check KL-SVA-001 --check KL-SVA-002`. Both checks cover `assert property` with one explicit positive or negative clock edge. Inferred clocks, event guards, `disable iff`, including a `default disable iff`, and complex sequences remain unclassified. So do procedural assertions inside a branch.

- **[KL-SVA-001](guide/KL-SVA-001.md)**  For `$past(signal)` or `$past(signal, N)` directly in a simple comparison, show the clock, signal and depth. Check history and initial values for the first N samples. Exclude implications, gated samples and explicit clock overrides.
- **[KL-SVA-002](guide/KL-SVA-002.md)**  When a simple `|->` or `|=>` antecedent is constant true, confirm whether every event should require the consequent. Reuse `seq-no-match` for constant false sequences. Evaluation counts and actual vacuous passes require runtime evidence.

The [tests](../../tests/test_sva.py) exercise these limits. There were no additional findings on the [two pinned projects](../EVALUATION.md). Statements outside this scope remain unevaluated.

<a name="coverage"></a>

## Seed sensitivity in coverage (opt-in)

Use [`--profile tb --check KL-COV-001`](guide/KL-COV-001.md) for a subset of [item 28](../PITFALLS.md). For a module-level covergroup without an event or arguments, this check resolves a cross to explicit coverpoints on distinct variables. It gives advice only when every axis meets these conditions.

- The variable is a simple module bit vector without an initializer.
- A single blocking assignment in an `initial` process drives the whole variable directly from a no-argument `$urandom` or a `$urandom_range` with distinct integer literal bounds.
- There are no additional references outside coverpoints. Even read-only uses can prevent a finding. Hierarchical references, explicit bins, `iff` and assignments through wrappers are excluded.

Replacing one assignment in the [example](../../tests/cases/cross.sv) with `y = 0;` removes the advice. The [controls](../../tests/test_coverage.py) also include a force from another process and an extra assignment in the same process. Consider how directed tests affect the random stream and distribution. The check cannot establish sample counts, coverage holes or unreachability. Enabling this rule added no findings on the [two pinned projects](../EVALUATION.md). Environment-specific item 29 remains deferred.

<a name="suite-pitfalls"></a>

## Checks from kirimasim-tests (opt-in)

These rules draw on [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests) and [past test fixes](../EVALUATION.md#suite-pitfalls). Some conformance tests use these constructs deliberately. The examples illustrate language semantics. They do not establish that a particular input occurs in a design.

Select one ID per `--check`, for example `--profile rtl --check KL-RTL-031` or `--profile tb --check KL-SVA-003`. For the complete sets, use the [RTL](../../examples/rtl-pitfalls.toml) or [testbench](../../examples/tb-pitfalls.toml) configuration with your sources. Rule links lead to illustrated examples in Japanese. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/).

### RTL assignments

| ID and severity | What the rule reports | Boundaries and controls |
|---|---|---|
| [`KL-RTL-031`](guide/KL-RTL-031.md) · advice | A whole-array assignment maps opposite unpacked index directions in declaration order. With `dst[3:0]` and `src[0:3]`, `dst[3]` takes `src[0]` (§7.6). | Require two names with fixed unpacked arrays of equal outer length. Exclude slices, element assignments and matching directions. For packed vectors see `KL-RTL-008`. |
| [`KL-RTL-032`](guide/KL-RTL-032.md) · advice or merged warning | A single-item concatenation isolates `{a + b}` from the wider destination. The carry can disappear before extension (§11.6.1). | Check two plain unsigned operands. Skip direct sums, signed or explicitly cast operands, multiple concatenation items and destinations no wider than the expression. |

### Testbench data and constraints

| ID and severity | What the rule reports | Boundaries and controls |
|---|---|---|
| [`KL-TB-010`](guide/KL-TB-010.md) · warning | A static initializer calls `std::process::self()` before `initial` and `always` start, even for a static local (§§6.8, 6.21, 9.7). | Resolve the built-in method. Skip automatic locals, user-defined lookalikes and assignment in a running process. |
| [`KL-TB-011`](guide/KL-TB-011.md) · advice | An associative array's `first`, `last`, `next` or `prev` receives a narrower integer key. Truncation can return −1, which tests true (§7.9.8). | Require a direct or negated call as an `if`, `while`, `do while` or `for` condition. Skip explicit status comparisons, saved results and keys of sufficient width. |
| [`KL-TB-012`](guide/KL-TB-012.md) · advice or merged warning | The accumulator of `sum()` can wrap before a wider assignment, initialization or a comparison in a constraint. For two 8-bit elements, 200 + 100 can become 44 (§§7.12.3, 18.5.7.2). | Require at least two fixed-array elements of unsigned integral type. Check simple `with` terms including selects and comparisons. Skip dynamic arrays and sufficiently wide terms such as `int'(item)` for the example. |
| [`KL-RAND-003`](guide/KL-RAND-003.md) · advice | A signed negative constant used as a `dist` weight with `:=` or `:/` has an unsigned interpretation. A 32-bit −1 means 4,294,967,295 (§18.5.3). | Skip nonconstant weights, unknown bits, unsigned expressions and nonnegative values. Use zero to exclude an item. The rule does not estimate probabilities. |
| [`KL-RAND-004`](guide/KL-RAND-004.md) · advice | A comparison in a class or inline constraint leaves an unsigned sum too narrow for the carry. With 4-bit addends, 9 + 9 can satisfy `a + b == 4'd2` (§§11.6, 18.3). | Check a direct sum on either side of a relational, `==` or `!=` comparison. Exclude signed operands, casts, explicit modulo operations and comparisons that widen the sum enough. |

For `KL-RTL-032` and `KL-TB-012`, a matching `slang/width-expand` at the same site with the same instance body and widths keeps its warning severity. The JSON finding records the original diagnostic in `originalDiagnostics`. Independent warnings such as `sign-conversion` remain separate.

### Assertions and coverage

| ID and severity | What the rule reports | Boundaries and controls |
|---|---|---|
| [`KL-SVA-003`](guide/KL-SVA-003.md) · advice | An immediate or explicitly clocked simple assertion tests `$onehot` or `$onehot0` on a named four-state signal. `$onehot(4'b01x0)` passes (§20.9). | Exclude two-state inputs, scalar `$onehot`, display calls and implications. In a direct conjunction, `!$isunknown(grant)` protects `grant`. Checking a different name or a partial slice leaves the advice in place. |
| [`KL-SVA-004`](guide/KL-SVA-004.md) · warning | The pass or fail action of `assert final` directly calls a subroutine that writes a module variable in the Postponed region (§§16.4, 4.4.2.9). | Link each call to the first assignment or increment/decrement in the straight-line prefix that updates module state. Skip `assert #0`, display-only actions and local-only writes. Do not follow branches or nested calls. |
| [`KL-COV-002`](guide/KL-COV-002.md) · advice | A comma between two `=>` operators gives alternatives for a single sample. `(1 => 2, 3 => 4)` describes the paths 1 → 2 → 4 and 1 → 3 → 4 (§19.5.2). | Check ordinary transition bins with simple integer literals or names. Skip separate transitions, lists confined to the endpoints, ranges and repetitions. |
| [`KL-COV-003`](guide/KL-COV-003.md) · advice | A toggle count and save status are stored inside the measured hierarchy before the next count. These writes can affect the comparison (§§40.3.2.3, 40.3.2.5). | Require consecutive blocking assignments from `$coverage_get`, `$coverage_save`, `$coverage_get` in a module's `initial` block and a subsequent comparison. Skip unresolved or different targets, measurements confined to a child, and maximum-count queries. |

See the regression cases for [expressions](../../tests/test_expression_pitfalls.py), [arrays](../../tests/test_array_pitfalls.py), [assertions and processes](../../tests/test_assertion_pitfalls.py), [coverage](../../tests/test_cov_pitfalls.py) and the [illustrated examples](../../tests/test_pitfall_guides.py).

<a name="uvm-contracts"></a>

## UVM calls and conditions (opt-in)

The [two-library evaluation](../EVALUATION.md#uvm-contracts) uses kirimasim-uvm-tests. Enable one rule with an option such as `--profile tb --check KL-UVM-005` or use the [sample configuration](../../examples/uvm-contracts.toml). Mixed mode checks TB sites only.

The six UVM rules issue advice after resolving declarations and types in `uvm_pkg`. A constant if condition can select the correct packing method in a macro. The checks skip the inactive arm when the front end has proved the condition. UVM clause numbers refer to IEEE 1800.2-2020.

| ID | What to review | Scope and controls |
|---|---|---|
| [`KL-UVM-004`](guide/KL-UVM-004.md) | `uvm_field_op::set` selects multiple reserved operations (§5.7.2.2). | Count distinct bits for COPY, COMPARE, PRINT, RECORD, PACK, UNPACK and SET using library constants. Skip unknown and dynamic flags. Extra user bits do not count. |
| [`KL-UVM-005`](guide/KL-UVM-005.md) | A constant size exceeds a packer's input or return width (§§16.5.4.8–9, 16.5.4.16–17). | Inspect `pack_field`, `pack_field_int`, `unpack_field` and `unpack_field_int`. Use the declared width. Skip dynamic sizes. Remaining stream capacity is a runtime question. |
| [`KL-UVM-006`](guide/KL-UVM-006.md) | `start_item` or `finish_item` receives a literal null or a sequence (§§14.2.6.2–3). | Check the type before implicit conversion. Skip ordinary item handles, even if they might hold a sequence at runtime, and calls to `start`. Skip a branch that `is_item()` or a failed `$cast` to `uvm_sequence_base` limits to items, so `` `uvm_do(child_sequence) `` is silent. |
| [`KL-UVM-007`](guide/KL-UVM-007.md) | A `default_sequence` wrapper registers a type outside the sequence hierarchy (§15.3.5). | Require a literal key in `uvm_config_db#(uvm_object_wrapper)::set` and a direct `get_type()` returning an object registry specialization. Check factory overrides separately. |
| [`KL-UVM-008`](guide/KL-UVM-008.md) | A terminating TLM-2 target initiates `connect` (§§12.3.5.1.4, 12.3.5.3.4). | Match methods declared on blocking and nonblocking target sockets. Skip passthrough sockets, user overrides and targets passed as providers. |
| [`KL-UVM-009`](guide/KL-UVM-009.md) | Direct construction of `uvm_reg_mem_built_in_seq`, a virtual class under §E.8.1. | Only when a library declares it concrete. Skip subclasses, `super.new`, macros and construction inside `uvm_pkg`. A front-end rejection takes precedence. |
| [`KL-TB-013`](guide/KL-TB-013.md) | A bitwise AND with a one-bit predicate uses only the least significant bit (IEEE 1800-2023 §§11.4.7–8, 11.6.1). | A direct if or loop condition combines an unsigned multibit name with negation, a comparison, `$onehot`, `$onehot0` or `$isunknown`. Skip explicit masks, selects, signed vectors and casts. |

`KL-TB-013` works without UVM. It issues advice unless a matching `slang/bitwise-op-mismatch` exists at the same operator in the same instance body. A merged finding retains the warning severity and the source diagnostic in `originalDiagnostics`.

[Flags and widths](../../tests/test_uvm_values.py) · [Sequences](../../tests/test_uvm_sequences.py) · [TLM-2 and construction](../../tests/test_uvm_contracts.py) · [Conditions](../../tests/test_boolean_guard.py) · [Illustrated examples](../../tests/test_uvm_guides.py)

<a name="sva-formal"></a>

## SVA assumptions and timing

[Evaluation and reproduction](../EVALUATION.md#sva-formal) · [Configuration](../../examples/sva-formal.toml) · [Illustrated examples in Japanese](guide/README.md#sva)

All eight checks emit advice for `tb`. Select one with `--profile tb --check KL-SVA-005`, or seven with `--config examples/sva-formal.toml`. They require an explicit rising or falling edge on a single one-bit clock. The patterns can be intentional, so the checks offer no automatic rewrite.

| ID | Trigger and review question |
|---|---|
| [`KL-SVA-005`](guide/KL-SVA-005.md) | An `assume property` excludes a required term of an implication antecedent. Cover the trigger separately to check for vacuous success. |
| [`KL-SVA-006`](guide/KL-SVA-006.md) | An assumption rules out a value or combination required by a `cover property`. A banned conjunction must be required in full. |
| [`KL-SVA-007`](guide/KL-SVA-007.md) | Two assumptions conflict. For `!at_start \|\| !rst_n` versus `rst_n`, `initialOnly` marks a conditional conflict if the initializer of `at_start` still holds at the first sample. |
| [`KL-SVA-008`](guide/KL-SVA-008.md) | Add one tick to a leading `##` delay after `\|=>` to get offsets from the antecedent end. An unbounded delay has a null `offsetMax`. |
| [`KL-SVA-009`](guide/KL-SVA-009.md) | Two terms with a delay range or one nonempty consecutive repetition range allow multiple antecedent ends. Includes `##[+]`, `##[*]` and `a[+]`. Selecting `first_match` changes the obligations. |
| [`KL-SVA-010`](guide/KL-SVA-010.md) | After a fixed-length antecedent, `\|=> $past(b)` or `\|=> $past(b,1)` reads the antecedent end while checking one sample later. Comparisons containing `$past` are excluded. |
| [`KL-SVA-011`](guide/KL-SVA-011.md) | A sequence `and` in the antecedent joins fixed-length branches with different endpoints. Inspect both ends and the consequent start relative to the common start. `intersect` also requires equal endpoints. |
| [`KL-SVA-012`](guide/KL-SVA-012.md) | On the affected fork, a later `disable iff` can hide an earlier failure or cover hit. Compare `earlyOffset` and `lastOffset` against the trace. |

`005`–`007` compare pairs of direct module-level properties on the same bound clock and edge. They extract one-bit names and their negations required by conjunctions. General disjunctions, procedural checks, explicit or default disables and state-transition reasoning are outside scope. When `007` reports an unconditional conflict, it suppresses cascading `005` and `006` findings on that edge.

`008`–`011` inspect direct implications in `assert property`. Independent risks can produce multiple IDs. Add `--check KL-SVA-012` for the `kirimasim-formal` fork at `38d1670` with `svlang 6c25f24`. It looks for an explicit single-signal disable or its negation with selected fixed chains that can fail early, bounded ranges, `first_match` and `if … else nexttime`. Covers are limited to bounded shapes with a possible early hit. It does not detect the installed version or infer the waveform.

<a name="unr-coverage"></a>

## UNR and coverage

[Evaluation and reproduction](../EVALUATION.md#unr-coverage) · [Illustrated RTL examples](guide/README.md#unr) · [Illustrated cover examples](guide/README.md#cov)

All nine checks are off by default. Select one with `--profile rtl --check KL-RTL-033` or `--profile tb --check KL-COV-004`. In `mixed`, each check runs only on files with its role. For covers inside the DUT, run `--config examples/rtl-unr.toml` and `--config examples/tb-unr.toml` separately on the same input.

| ID | Trigger and review question |
|---|---|
| [`KL-RTL-033`](guide/KL-RTL-033.md) | An ordinary four-state `case` lists all binary encodings and has a nonempty `default`. Check the source of X/Z and the recovery requirement. |
| [`KL-RTL-034`](guide/KL-RTL-034.md) | A direct `if` inside a single constant item tests a bit of the selector. The finding identifies the excluded arm and the declared index. |
| [`KL-RTL-035`](guide/KL-RTL-035.md) | An initialized internal flag only gets one conditional write of the opposite value in a rising-edge `always_ff`. Review the return toggle direction. |
| [`KL-RTL-036`](guide/KL-RTL-036.md) | Adjacent blocking assignments write opposite constants to one internal bit in a clocked process. Comparing settled samples can miss the intermediate value. |
| [`KL-RTL-037`](guide/KL-RTL-037.md) | A single case label or direct equality in the same process tests a selector value absent from its initializer and all constant updates. Check for recovery-only states. |
| [`KL-RTL-038`](guide/KL-RTL-038.md) | In `if (c == K) … else if (c > K) … else c <= c + 1`, the counter starts at or below K and all other writes stay in range. Review how to exercise the above-limit branch. |
| [`KL-COV-004`](guide/KL-COV-004.md) | A required vector equality and bit test conflict at one sample. `index` is the declared index and `lsbOffset` is the distance from the least significant bit. |
| [`KL-COV-005`](guide/KL-COV-005.md) | Logical comparisons exclude every binary encoding. With X/Z, some inequalities can be unknown, so this predicate can miss an ordinary `case` default. |
| [`KL-COV-006`](guide/KL-COV-006.md) | Direct module-level labels sample the same bound predicate at the same clock edge. Compare the later label with the first before counting independent goals. |

`033` and `034` require ordinary case matching and skip dynamic, X/Z and wildcard items. `035`–`038` focus on internal variables driven by one procedure. `037` and `038` require a declaration initializer, a 2–64 bit unsigned variable and whole-variable nonblocking writes in one rising-edge `always_ff`. Partial writes, competing drivers and potential writes through reference ports are excluded.

`004`–`006` inspect a single sample in an explicitly clocked `cover property`. `004` accepts unsigned values up to 64 bits and `005` up to 12. `006` skips disables, calls and labels in other scopes. It compares expression trees without algebraic rewriting. Multiple labels may be intentional.

These checks give static advice. They do not prove reachability, replace measured counts or merge or exclude coverage points.

<a name="ddr"></a>

## DDR mutation tests

[Evaluation and reproduction](../EVALUATION.md#ddr) · [RTL examples](guide/README.md#ddr-rtl) · [TB examples](guide/README.md#ddr-tb)

All ten are opt-in advice. Select individual checks with `--profile rtl --check KL-RTL-039` or `--profile tb --check KL-TB-014`. In `mixed` each check runs only on files with its role.

| ID | Trigger and review question |
|---|---|
| [`KL-RTL-039`](guide/KL-RTL-039.md) | Both `+:` operands of an equality or inequality omit the last bit of a common stride. Is that bit metadata or part of the row number? |
| [`KL-RTL-040`](guide/KL-RTL-040.md) | A four-part concatenation reverses two adjacent bits between descending slices of the same bus. Check the address map. |
| [`KL-RTL-041`](guide/KL-RTL-041.md) | A gated data bit clears a flag before an `else if` can set it in `always_ff`. Check write-one-to-clear priority against a simultaneous event. |
| [`KL-RTL-042`](guide/KL-RTL-042.md) | One counter reads a signal while at least two peers clear to zero under an OR of two controls in `always_ff`. Check reset and software clear separately. |
| [`KL-RTL-043`](guide/KL-RTL-043.md) | A continuous assignment drives READY with negated VALID, alone or in a logical OR. Check any address or capacity requirements while idle. |
| [`KL-RTL-044`](guide/KL-RTL-044.md) | A bitwise OR combines input WSTRB with replicated WLAST across its full width. Exercise partial and zero-byte last beats. |
| [`KL-TB-014`](guide/KL-TB-014.md) | An explicit integral cast follows division and multiplication of `$realtime` by the same real constant. Review units and rounding. |
| [`KL-TB-015`](guide/KL-TB-015.md) | `==` or `!=` compares scaled `$realtime` to a variable or arithmetic on it. Can adjacent ticks still be distinguished? |
| [`KL-TB-016`](guide/KL-TB-016.md) | A real-valued delay subtracts the current time from a target. Check rounding to ticks late in the run. |
| [`KL-TB-017`](guide/KL-TB-017.md) | A false literal guards an `if`, or a literal fixes an entire logical AND or OR in `if` or `return`. Use a negative test to exercise the checker. |

The bus checks match channel and prefix without regard to case, for example `s_axi_awvalid` and `s_axi_aw_ready`. Check 043 requires a one-bit input and output on AW, W, B, AR or R. Check 044 uses W only and accepts an internal WLAST. Review the driver or expression against the specification and its consumers before concluding that a protocol violation or data loss occurs.

Time scales must be positive real literals or real parameters. Checks 014 and 015 exclude a factor of one. Check 017 skips parameter switches, literals containing X/Z and simple constant returns.

<a name="template"></a>

## UVM template mutations and coverage accounting

[Evaluation and reproduction](../EVALUATION.md#template) · [DMA and register examples](guide/README.md#template-rtl) · [Coverage examples](guide/README.md#cov)

All nine are opt-in advice. Select individual checks with `--profile rtl --check KL-RTL-046` or `--profile tb --check KL-COV-007`. In `mixed` each check follows its file role.

| ID | Trigger and review question |
|---|---|
| [`KL-RTL-045`](guide/KL-RTL-045.md) | One entry in a complete remainder-to-mask `case` disagrees with the pattern of setting the low N bits. The default for zero remainder must enable all lanes. |
| [`KL-RTL-046`](guide/KL-RTL-046.md) | Two aligned concatenations combine overlapping fields by bitwise OR. Compare against addition with a shared set bit. |
| [`KL-RTL-047`](guide/KL-RTL-047.md) | A widened sum tests at or above the address-space size. A byte count ending exactly there still fits. |
| [`KL-RTL-048`](guide/KL-RTL-048.md) | In a zero-default `always_comb` read mux, at least two full-width inputs pass through directly and one loses its upper bits to a mask. |
| [`KL-RTL-049`](guide/KL-RTL-049.md) | An input connection replaces the high bits of an equal-width signal with zeros. Exercise each upper bit through readback. |
| [`KL-RTL-050`](guide/KL-RTL-050.md) | In a set-first flag bank, a reduction OR clears a flag on writes to at least two individually cleared peers. Verify the write-data bits. |
| [`KL-COV-007`](guide/KL-COV-007.md) | Identifies an ordinary `bins ... = default` in a coverpoint. Check that reports exclude it from scored bins and missed goals. |
| [`KL-COV-008`](guide/KL-COV-008.md) | A coverpoint or cross declares a constant zero `option.weight`. Sampling can continue without contributing to the instance score. |
| [`KL-TB-018`](guide/KL-TB-018.md) | kirimasim 0.7.4 only. A fixed unpacked array slice goes directly to a DPI-C input open array. Whole dynamic arrays and queues are outside this check. |

[KL-RTL-041](guide/KL-RTL-041.md) reviews priority between clear and set. [KL-RTL-042](guide/KL-RTL-042.md) now accepts counter increments guarded by an `if` without an `else`. Both remain individually selectable.

The accounting checks identify declarations for review. They cannot verify the report writer or runtime bin counts. Select the version-specific DPI-C advice with `--profile tb --check KL-TB-018`. The CLI does not detect the simulator version.

<a name="kirima-uvm"></a>

## Portability checks from Kirima UVM

[Evaluation and reproduction](../EVALUATION.md#kirima-uvm) · [Configuration](../../examples/tb-kirima-uvm.toml)

All twelve checks are opt-in advice for `tb`. They inspect calls and types bound to declarations in `uvm_pkg`. They do not identify the library version or predict runtime state. A test deliberately exercising a boundary can trigger a finding.

| Guide (Japanese) | What to review | Upstream evidence |
|---|---|---|
| [`KL-UVM-010`](guide/KL-UVM-010.md) | A pattern in `uvm_config_db::set`'s `field_name`. Accellera 2020.3.2 looks up the field by its exact name. | [config-field](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/config-field.md) |
| [`KL-UVM-011`](guide/KL-UVM-011.md) | A caret, dollar sign, vertical bar, brace or backslash in a simplified pattern can be interpreted as a regex operator. | [glob-literal](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-literal.md) |
| [`KL-UVM-012`](guide/KL-UVM-012.md) | A `+` in a simplified pattern is literal without regex DPI in Accellera 2020.3.2. Consider `?*` for one or more characters. | [glob-plus](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-plus.md) |
| [`KL-UVM-013`](guide/KL-UVM-013.md) | `uvm_comparer.set_show_max(0)` can either remove the limit or hide every field miscompare. | [show-max](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/show-max.md) |
| [`KL-UVM-014`](guide/KL-UVM-014.md) | `set_response_queue_error_report_enabled(0)` can hide dropped responses when the queue fills. | [response-report-default](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response-report-default.md) |
| [`KL-UVM-015`](guide/KL-UVM-015.md) | `set_response_queue_depth(0)` leaves no room for a new response. The unbounded setting is `-1`. | [response-depth-check](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response-depth-check.md) |
| [`KL-UVM-016`](guide/KL-UVM-016.md) | A literal null in `uvm_reg.set_frontdoor` can cause a null dereference. The rule excludes `uvm_mem`. | [frontdoor-clear](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/frontdoor-clear.md) |
| [`KL-UVM-017`](guide/KL-UVM-017.md) | Integer `/ 8`, `>> 3` or `>>> 3` on `uvm_reg_bus_op.n_bits` drops a partial last byte. | [bus-partial-bits](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/bus-partial-bits.md) |
| [`KL-UVM-018`](guide/KL-UVM-018.md) | A burst comparison or plain `case` label on `uvm_reg_bus_op.kind`. A shared label or a single `||` or `&&` condition that also tests the corresponding per-beat kind is accepted. | [mem-bus-kind](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/mem-bus-kind.md) |
| [`KL-UVM-019`](guide/KL-UVM-019.md) | A `get_value` or `set_value` index reaches or exceeds the size just set on the same register item. | [reg-item-index](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/reg-item-index.md) |
| [`KL-UVM-020`](guide/KL-UVM-020.md) | An automatic `uvm_queue` initialized with `new` is still empty at a `pop_front` or `pop_back` call. | [queue-empty](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/queue-empty.md) |
| [`KL-UVM-021`](guide/KL-UVM-021.md) | Enabling or disabling recording immediately after `accept_tr` or `begin_tr` on the same transaction. | [tr-state](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/tr-state.md) |

`011` and `012` inspect the pattern in `uvm_is_match` and `inst_name` in `uvm_config_db::set`, excluding `/.../`. Checks `010`–`015` require constants. Checks `019` and `021` require adjacent operations on the same variable. Check `020` stops tracking an empty queue at other uses or changes of control flow.

<a name="series-verification"></a>

## Verification cases from six kirimasim projects

[Evaluation and reproduction](../EVALUATION.md#series-verification) · [Two RTL checks](../../examples/rtl-series.toml) · [Eight TB checks](../../examples/tb-series.toml) · [One AMS check](../../examples/tb-ams.toml)

All checks are opt-in advice. For example, use `--profile tb --check KL-SVA-014` to select the vector edge check alone. The upstream sources include deliberate tests and examples that already use guards.

| Guide (Japanese) | What to review | Upstream case |
|---|---|---|
| [`KL-RTL-051`](guide/KL-RTL-051.md) | A bit feeds its own driver through continuous assignments without delays. Tracks fixed slices and concatenations by bit. | [bit_cycles.py](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/tests/bit_cycles.py#L520-L580) |
| [`KL-RTL-052`](guide/KL-RTL-052.md) | Grant stays high or follows request while the busy branch only clears the pending flag and response. Check consecutive accepted requests. | [W2](https://github.com/kurochan001/kirimasim-bench/commit/048abfd43ec572791c135497813d77bb7af35802) |
| [`KL-COV-009`](guide/KL-COV-009.md) | An instance operation such as `sample()` immediately uses an embedded covergroup after a shallow copy without a guard. | [#432](https://github.com/kurochan001/kirimasim/issues/432) |
| [`KL-COV-010`](guide/KL-COV-010.md) | The constructor assigns an instance constant used in a bin definition after constructing its covergroup. Excludes uses only at sampling or in `iff`. | [#467](https://github.com/kurochan001/kirimasim/issues/467) |
| [`KL-SVA-013`](guide/KL-SVA-013.md) | A clocked concurrent property compares a current value read via `const'` with a sampled signal, or uses that cast as the first argument of `$sampled` or `$past`. | [#435](https://github.com/kurochan001/kirimasim/issues/435) |
| [`KL-SVA-014`](guide/KL-SVA-014.md) | A nonconstant multi-bit integral argument to `$rose` or `$fell` tests only its least significant bit, index 3 for `[0:3]`. | [sampled.py](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/tests/sampled.py#L103-L113) |
| [`KL-SVA-015`](guide/KL-SVA-015.md) | A parent forwards an input directly or through one alias to the antecedent of a child's same-sample assumption about its output. Check who guarantees that assumption. | [contracts.sv](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/examples/contracts.sv#L3-L17) |
| [`KL-SVA-016`](guide/KL-SVA-016.md) | An `assert` repeats an `assume` in the same module, matching clock, edge, simple disable condition and expression including temporal operators. | [boundaries.py](https://github.com/kurochan001/kirimasim-formal/blob/5869a35d344e6f073806e178faa0c42323472db1/kirima/boundaries.py#L57-L73) |
| [`KL-TB-019`](guide/KL-TB-019.md) | A discarded `$value$plusargs` result precedes `$readmemh`, `$readmemb` or `$fopen` using the same filename in a straight-line block. Excludes initialized or previously referenced variables. | [REGFILE](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/PLAN.ja.md#L235-L246) |
| [`KL-TB-020`](guide/KL-TB-020.md) | `$finish` immediately follows `$error`. A runner checking only the exit code can count a failing test as a pass. | [m1c](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/notes/m1c-proposal.ja.md#L31-L44) |
| [`KL-AMS-001`](guide/KL-AMS-001.md) | One-bit nets or variables in one module have names that collide under the bridge's ASCII case folding. | [ambiguous.sv](https://github.com/kurochan001/kirimasim-ams/blob/21c351a15f5821734bab2e35362e0c6b9c181777/tests/ambiguous.sv#L3-L7) |

`KL-RTL-051` bounds bit expansion at module scope and skips dynamic indexing and cross-hierarchy paths. `052` expects W2-style request, grant and response-valid names and branches. Use it where consecutive requests can be accepted and each acceptance requires a response.

`KL-SVA-015` cannot establish the environment's constraints. `016` compares bound expression trees and can miss logically equivalent forms. `KL-TB-019` does not follow initialization through other processes or tasks. `KL-AMS-001` does not read the netlist or `+ams_scope`.

<a name="verification"></a>

## RTL values, testbench stimulus and UVM checking and arbitration

[Trials and reproduction](../EVALUATION.md#verification) · [Two RTL checks](../../examples/rtl-verification.toml) · [Eight TB and UVM checks](../../examples/tb-verification.toml)

All ten checks are optional advisories. A `KL-RTL-053` finding merged with a width expansion warning retains warning severity. The sources include working examples and plans. W2 provides the reset example. The SoC link gives planning context only.

| Guide (Japanese) | What to review | Source |
|---|---|---|
| [`KL-RTL-053`](guide/KL-RTL-053.md) | Two unsigned operands are added into a narrow intermediate that is widened later. Excludes self-addition, part selects and multiple writers. | [adder.sv](https://github.com/kurochan001/kirima-db/blob/f63a42f8ada315ab176bd36047e51a96472a99b1/samples/material/adder.sv#L3-L6) |
| [`KL-RTL-054`](guide/KL-RTL-054.md) | A dynamic conditional with an all-Z literal branch drives a two-state destination. Explicit casts to two-state values are excluded. | [kirimaspice](https://github.com/kurochan001/kirimaspice/blob/7c84adfe675edef0506dd88106bfdd05e919edf7/docs/MIXED_SIGNAL.ja.md#L77-L90) |
| [`KL-TB-021`](guide/KL-TB-021.md) | A blocking update propagates through one to three undelayed assignments to another process or a directly connected child sampling on the same edge. | [DMA](https://github.com/kurochan001/lsi-verification-handbook/commit/bfa9e79f793166c1bccf81d2bd208592d728e8cc) |
| [`KL-TB-022`](guide/KL-TB-022.md) | A file operation uses an unchecked `$fopen` result. Includes a constructor opening a field used by a method of the same class. Branches and intervening user calls stop tracking. | [recorder](https://github.com/kurochan001/kirima-db/blob/f63a42f8ada315ab176bd36047e51a96472a99b1/samples/material/adder_tb.sv#L12-L34) |
| [`KL-TB-023`](guide/KL-TB-023.md) | An `initial` block waits for an edge and releases reset with a blocking assignment. The check matches reset name and polarity to a test on that same edge. | [W2](https://github.com/kurochan001/kirimasim-bench/blob/b7fa802500d20eff0cac44a2159b1ba0537c25d2/workloads/w2/tb.sv#L99-L114) · [SoC](https://github.com/kurochan001/kirimasim-riscv-soc/blob/82ec50df3fbcc0159a53683efae229df5a63685b/docs/PLAN.ja.md#L13-L16) |
| [`KL-TB-024`](guide/KL-TB-024.md) | The interval from a data change to the reference edge falls short of a child’s `$setup` limit. Requires direct one-bit connections, matching timescales and integer delays in one parent `initial` block. Simultaneous events are excluded. | [timing.sv](https://github.com/kurochan001/kirimasim-vscode/blob/3702485c3667a5ddff7551bec6cba7c36c3f84fa/test/fixtures/timing.sv#L3-L20) |
| [`KL-TB-025`](guide/KL-TB-025.md) | A stream mixes live and null class handles while the destination reserves space for every slot. Includes constant ranges of fixed arrays. Packing only live bits is excluded. | [slang](https://github.com/kurochan001/slang/commit/03ba71723e28c2addb445f2fe2e202a8455275a1) |
| [`KL-UVM-022`](guide/KL-UVM-022.md) | A `NO_REG_TESTS` resource under `REG::` can exclude built-in tests by its presence even if its value is zero. Includes simple forwarding helpers. | [UVM RAL](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-reg-sequences/README.ja.md#L107-L117) |
| [`KL-UVM-023`](guide/KL-UVM-023.md) | The final fixed-count loop in `run_phase` pushes an expected item and pops one only at a queue threshold of two or more. A call to `drop_objection(this)` follows immediately. | [uvm-builder](https://github.com/kurochan001/kirimasim-uvm-builder/blob/0c47506153e4876ed7e070e41a543b56800827d1/docs/testbench.ja.md#L149-L189) |
| [`KL-UVM-024`](guide/KL-UVM-024.md) | Concurrent sequences specify different constant priorities on one sequencer. The check requires an explicit FIFO selection immediately before the fork or a fresh sequencer with a known FIFO default. | [UVM layering](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-layering/README.ja.md#L152-L161) |

Race and setup findings cover statically traceable code. They do not establish a simulation order or verify physical timing. For UVM, separately verify concurrent queue drains, conditional resource registration and any run-time arbitration changes.

<a name="runtime"></a>

## Inactive verification code

[Evaluation and reproduction](../EVALUATION.md#runtime) · [Six-check configuration](../../examples/tb-runtime.toml)

All checks are opt-in advice. For example, use `--profile tb --check KL-TB-027` to select the process check alone. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/).

| Guide (Japanese) | What to review | Clauses |
|---|---|---|
| [`KL-TB-026`](guide/KL-TB-026.md) | A `foreach` body calls `delete`, `insert`, `push_*` or `pop_*` on the array it is visiting. Excludes calls followed by `break` or `return`, other arrays and element operations such as `q[i].delete()`. | 12.7.3 |
| [`KL-TB-027`](guide/KL-TB-027.md) | One process runs `join_none`, `join_any` and `disable fork` in that order, which also ends the earlier background process. Excludes a race wrapped in its own `fork…join` and code that ends the simulation next. | 9.3.2, 9.6.3 |
| [`KL-TB-028`](guide/KL-TB-028.md) | A loop randomizes one object constructed before it and repeatedly sends the same handle to a mailbox or queue. Excludes loops with a construction, assignment, timing control or task call. | 8.12, 15.4.3 |
| [`KL-RAND-005`](guide/KL-RAND-005.md) | A signed remainder such as `$random % 10` can be negative. Excludes `{$random}`, `$urandom` and unsigned divisors. | 11.4.3, 11.8.1, 20.14 |
| [`KL-SVA-017`](guide/KL-SVA-017.md) | `disable iff` uses the opposite level from the asynchronous reset of an `always_ff` in the same module. The assertion is disabled during normal operation. Includes comparisons with a constant, such as `rst_n !== '0`. | 9.2.2.4, 11.8.2, 16.12 |
| [`KL-COV-011`](guide/KL-COV-011.md) | A constructed covergroup has no sampling event and no `sample()` call in any analyzed source. | 19.3, 19.8 |

Use `KL-COV-011` when analyzing the complete testbench. It reports a false positive if the file that calls `sample()` is missing. `KL-SVA-017` does not determine the level of a synchronous reset, a reset only observed by an interface or a connection across the hierarchy. `KL-TB-026`–`028` and `KL-COV-011` skip the contents of `uvm_pkg`.

<a name="soc"></a>

## RISC-V SoC interrupts, CPU connections and monitors

[Trials and reproduction](../EVALUATION.md#soc) · [Interrupts](../../examples/rtl-riscv.toml) · [0.7.5 VM](../../examples/rtl-kirimasim-075.toml) · [TB and SVA](../../examples/tb-riscv.toml)

These are optional advisories. Use `--profile tb --check KL-TB-029` to select one. The timer and PLIC have opposite requirements at equality, so they have separate diagnostics.

| Guide (Japanese) | What to review | Reference |
|---|---|---|
| [`KL-RTL-055`](guide/KL-RTL-055.md) | An unsigned 64-bit `mtime` and `mtimecmp` drive one-bit `timer_irq` or `mtip`. Use `>=` so the interrupt becomes pending at the deadline. | [Ibex](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/timer_tb.sv#L38-L47) |
| [`KL-RTL-056`](guide/KL-RTL-056.md) | One `always_comb` sets a selector and reads the mux output into another variable. The other conditionally overwrites a default value. This targets a non-convergence example on kirimasim 0.7.5 VM. | [CVA6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/vector_repro.sv#L7-L21) |
| [`KL-RTL-057`](guide/KL-RTL-057.md) | A PLIC notification compares an unsigned priority and threshold of equal width. Use `>` to mask equal priorities. | [PLIC](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/io_devices.svh#L52) |
| [`KL-TB-029`](guide/KL-TB-029.md) | An open `cvxif_req_o` accompanies a constant zero across the entire packed `cvxif_resp_i` struct with scalar `compressed_ready` and `issue_ready`. Check how the core receives a rejection for unsupported instructions. | [CV-X-IF](https://github.com/kurochan001/kirimasim-riscv-soc/commit/49704d4a52aa0a4586cee9a3ab94d76f23c6b903) |
| [`KL-TB-030`](guide/KL-TB-030.md) | An `always` monitor compares the same signal as a concurrent assertion on the same edge. Immediate `$finish` on a mismatch may cut off its failure report. Includes `#0` in a module. | [soc_tb](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/soc_tb.sv#L60-L72) |
| [`KL-SVA-018`](guide/KL-SVA-018.md) | Only one half of a fixed one-cycle response check is present. Pair the response after acceptance with an idle response check after non-acceptance. Requires common prefixes for `req`, `gnt` and `valid`, matching clock events and compatible disable conditions. | [M6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/verification.svh#L139-L147) |

`055` and `057` check a single comparison in an undelayed continuous assignment or net declaration. Reversed operands and simple AND enables are supported. PLIC priorities use `source_priority`, `uart_priority`, `irq_priority` or `plic_priority`. Thresholds use `threshold_value`, `threshold`, `m_threshold`, `s_threshold` or `plic_threshold`. Outputs use `machine_irq`, `supervisor_irq`, `plic_irq`, `meip` or `seip`. Both checks allow `_i` on inputs and `_o` on outputs.

`KL-RTL-056` is a version-specific compatibility check. It does not determine convergence or prove a combinational loop. `KL-SVA-018` matches simple `|=>` forms. Review its applicability for variable latency, multiple outstanding requests or checks implemented in other modules.

<a name="handbook"></a>

## Checks from the LSI verification handbook

[Trials and reproduction](../EVALUATION.md#handbook) · [RTL](../../examples/rtl-handbook.toml) · [TB](../../examples/tb-handbook.toml) · [Verilator](../../examples/tb-verilator.toml) · [Yosys](../../examples/tb-yosys.toml)

These are optional advisories. They cover faults that remained while the regression passed and mistakes that a tool accepts without an error.

| Guide (Japanese) | What to review | Reference |
|---|---|---|
| [`KL-RTL-058`](guide/KL-RTL-058.md) | A count that only reset clears is stored in an array, and a relational operator orders two entries. After the count wraps, a new entry looks older. | [AXI reorder](https://github.com/kurochan001/lsi-verification-handbook/commit/980d87cea08fcfe1c9522c309f130363b19db5f3) |
| [`KL-RTL-059`](guide/KL-RTL-059.md) | A loop with a constant limit reads part of an array, while a write index can select beyond it. Applies only if nothing compares that index. | [Performance monitor](https://github.com/kurochan001/lsi-verification-handbook/commit/45f853d93a9cd7a8a6976bd0c51b14ac0d35842f) |
| [`KL-RTL-060`](guide/KL-RTL-060.md) | A function called from a continuous assignment, a net declaration or `always @*` reads a changing signal that is not an argument. | [Scan logic](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-scan-atpg/rtl/scan_logic.sv#L13-L22) |
| [`KL-RTL-061`](guide/KL-RTL-061.md) | Every signal read by `always @*` has a declared initial value, and the block determines a four-state output without one. | [8b/10b](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-linecode-8b10b) |
| [`KL-RTL-062`](guide/KL-RTL-062.md) | A continuous assignment does not hold `pready` low during the register reset. Applies if the reset process uses `pready` to accept a transfer. | [APB](https://github.com/kurochan001/lsi-verification-handbook/commit/0c037651409e49317409a4bbba2622878dbd89c5) |
| [`KL-TB-031`](guide/KL-TB-031.md) | A relational test on a four-state instance output decides a failure, and nothing else rejects X on that output. | [Activation](https://github.com/kurochan001/lsi-verification-handbook/commit/3dfd03a9cd96391a17005cd4d36efecbdf35bc49) |
| [`KL-TB-032`](guide/KL-TB-032.md) | An index that grows with overridable parameters reaches the end of a vector declared with a literal width. | [MXFP4](https://github.com/kurochan001/lsi-verification-handbook/commit/7cc489cf593dc71090f0cc595aa260e86130154d) |
| [`KL-SVA-019`](guide/KL-SVA-019.md) | Six measured sequence forms that Verilator 5.052 or 5.054 accepts, with results that differ from the standard. | [SVA probes](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/probes/eval.sv) |
| [`KL-SVA-020`](guide/KL-SVA-020.md) | A procedural immediate `assert`, `assume` or `cover` reads a signal inside an instance. Yosys 0.70 turns the name into an undriven wire. | [Register proof](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-register-formal) |
| [`KL-COV-012`](guide/KL-COV-012.md) | A cover that matches the register reset alone or only its release. | [Startup reset](https://github.com/kurochan001/lsi-verification-handbook/commit/05e957ff9eb4c7dcbbc89bd0ee2a6a6bc79fc179) |

`KL-RTL-058` and `KL-RTL-059` do not determine whether a run reaches the failing value. If another mechanism limits the count or the index, review the check for that limit. `KL-RTL-062` is a design policy that keeps transfers from being lost. AMBA APB does not require it.

`KL-SVA-019` and `KL-SVA-020` reflect results measured with specific tools and releases. The CLI does not detect either. `KL-TB-031` leaves equality comparisons to [`KL-TB-001`](guide/KL-TB-001.md), so use both.

<a name="semantics"></a>

## Values and ordering set by the language

[Evaluation and reproduction](../EVALUATION.md#semantics) · [One RTL check](../../examples/rtl-semantics.toml) · [Ten TB checks](../../examples/tb-semantics.toml)

These checks look for legal code whose standard behavior often differs from what its author expects. All are opt-in advice. For example, use `--profile tb --check KL-TB-035` to select one. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/).

| Guide (Japanese) | What to review | Clauses |
|---|---|---|
| [`KL-RTL-063`](guide/KL-RTL-063.md) | A fixed-size streaming concatenation is assigned directly to a wider fixed-size target. The value is left-aligned with zeros in the low bits. Excludes dynamically sized streams and targets. | 11.4.14 |
| [`KL-TB-033`](guide/KL-TB-033.md) | A static variable in a procedure or subroutine reads a variable, an argument or `$time` in its initializer, which runs once before time 0. Excludes constants, type and size queries and `automatic`. | 6.21, 10.5 |
| [`KL-TB-034`](guide/KL-TB-034.md) | A static task or function calls itself and then reads a shared argument or variable. Excludes tail recursion, values replaced before the read and class methods. | 13.3.1, 13.4.2 |
| [`KL-TB-035`](guide/KL-TB-035.md) | An `initial` block or task writes a variable and reads the result of a continuous assignment in the same time step. Excludes `<=`, delayed assignments, `$strobe` and `$monitor`. | 4.7, 4.9.1 |
| [`KL-TB-036`](guide/KL-TB-036.md) | An integer division in a delay has a nonzero remainder after elaboration. Excludes exact divisions, real operands and values that change at run time. | 9.4.1, 11.4.3 |
| [`KL-TB-037`](guide/KL-TB-037.md) | A delay does not fit the time precision of its own module and is rounded. Constants other than literals are reported only if they change by at least 1%. Silent without a time scale. | 3.14.1 |
| [`KL-TB-038`](guide/KL-TB-038.md) | `wait fork` waits for a child with an endless `forever` loop, and a statement follows it. Excludes loops that can exit, processes with `disable` or `kill`, and a final `wait fork`. | 9.6.1 |
| [`KL-TB-039`](guide/KL-TB-039.md) | An override called from the base constructor writes a property of the derived class. Initialization then discards the value. Excludes properties set again in the derived constructor. | 8.7 |
| [`KL-TB-040`](guide/KL-TB-040.md) | A process waits for the same raw edge as a clocking block and then reads an input clocking variable. Excludes `0(cb)`, edges with `iff` and reads after another wait. | 14.10, 14.13 |
| [`KL-RAND-006`](guide/KL-RAND-006.md) | A derived class declares a random variable with the same name as an inherited one. The base constraint still applies only to the hidden variable. Excludes constraints replaced by name and constraints that link both through `super.`. | 8.14, 18.5.2 |
| [`KL-SVA-021`](guide/KL-SVA-021.md) | The consequent of an `assert property` contains an unbounded `##[m:$]` or ends with `[->n]` or `[=n]`. A missing response is not reported as a failure. Excludes `strong`, explicit `weak`, `assume` and `cover`. | 16.12.2 |

`KL-TB-036` and `KL-TB-037` have different causes. The first loses a fraction inside the expression, the second when the delay is rounded to the time precision. `#(5 / 2.0)` still triggers `KL-TB-037` with a precision of 1 ns. `KL-SVA-021` also reports responses that have no deadline by design. State `strong` or `weak` explicitly if that is intended.

<a name="suite-findings"></a>

## Checks from test fixes and tool differences in kirimasim-tests

[Comparison of revisions and tool results](../EVALUATION.md#suite-findings) · [Four RTL checks](../../examples/rtl-suite.toml) · [Seven TB checks](../../examples/tb-suite.toml)

These checks build on mistakes fixed in [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests) and on code for which a simulator gave a result that differs from the standard. All are opt-in advice. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/).

| Guide (Japanese) | What to review | Clauses and original case |
|---|---|---|
| [`KL-RTL-066`](guide/KL-RTL-066.md) | An `always_comb`, `always_latch` or `always @*` block reads a variable and then assigns the same part of it. That assignment does not run the block again, so the read gets the value of the previous run. Excludes a target on its own right-hand side, variable indices and blocks with delays. | 9.2.2.2.1. [Fix](https://github.com/kurochan001/kirimasim-tests/commit/4e9c592684e53cdfc414eaf2851132932348deaa) |
| [`KL-RTL-067`](guide/KL-RTL-067.md) | A parameter without a type holds `'1`, `'x` or `'z` and is used in an expression or target wider than one bit. Excludes declarations with a type or range and `'0`. | 5.7.1, 6.20.2. [Contested readings](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/interpretation-splits.en.md) |
| [`KL-RTL-068`](guide/KL-RTL-068.md) | Two forms that Icarus Verilog 13.0 evaluates incorrectly: `>>>=`, `/=` and `%=` on signed elements, and dimensions built from a typedef of an array. | 7.4, 11.4.1. [Recorded differences](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md) |
| [`KL-RTL-069`](guide/KL-RTL-069.md) | Two forms that Verilator 5.052 and 5.054 evaluate incorrectly: large unsized decimals, and unpacking a stream whose width is not a multiple of the slice size. | 5.7.1, 11.4.14.3. [Recorded differences](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052) |
| [`KL-TB-047`](guide/KL-TB-047.md) | A clock never stops, and the analyzed sources contain no `$finish` or other way to end the simulation. The check does not test whether a call is reachable. | 4.4, 20.2. [#4](https://github.com/kurochan001/kirimasim-tests/issues/4), [#90](https://github.com/kurochan001/kirimasim-tests/issues/90) |
| [`KL-TB-048`](guide/KL-TB-048.md) | A process changes a signal repeatedly without letting time pass, while another process in the same module waits for the value in between or counts the edges. | 4.6, 9.4.2, 9.4.3. [#109](https://github.com/kurochan001/kirimasim-tests/issues/109) |
| [`KL-TB-049`](guide/KL-TB-049.md) | A process drives a clocking variable with `<=` and reads the underlying signal immediately or exactly one output skew later. | 14.16. [#42](https://github.com/kurochan001/kirimasim-tests/issues/42) |
| [`KL-TB-050`](guide/KL-TB-050.md) | Five forms that behave differently from the standard in Icarus Verilog 13.0, covering virtual methods, queues, `disable fork` and string comparisons. Silent when the input includes UVM. | 7.10.1, 8.20, 9.6.3. [Recorded differences](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md) |
| [`KL-TB-051`](guide/KL-TB-051.md) | Four forms that behave differently from the standard in Verilator 5.052 and 5.054: `final` after `$fatal`, `stop()` on a covergroup and the two forms of `KL-RTL-069`. | 9.2.3, 19.8. [Recorded differences](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052) |
| [`KL-TB-052`](guide/KL-TB-052.md) | The only `initial` procedure of a `program` ends with `fork … join_none`. The started processes end together with the program. | 24.3 |
| [`KL-TB-053`](guide/KL-TB-053.md) | `void'($cast(…))` discards the result that reports a failure. Excludes destinations compared with `null` in the same process. | 6.24.2, 8.16. [#47](https://github.com/kurochan001/kirimasim-tests/issues/47) |

The four rules named after a tool cover only the measured forms and releases. The CLI does not detect the simulator, so select the rules for the tools that you use. To review a single form in a large design, filter by `evidence.form` in the JSON report.

<a name="uvm-suite"></a>

## UVM library behavior found by kirimasim-uvm-tests

[Evaluation and reproduction](../EVALUATION.md#uvm-suite) · [Seven-check configuration](../../examples/tb-uvm-suite.toml)

[kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests) derives its expected results from IEEE 1800.2-2020 and runs them with several UVM libraries. These checks come from the differences it found. All are opt-in. Select one with `--profile tb --check KL-UVM-026`. `KL-TB-054` is a warning because the code is outside the grammar of [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/). The six `KL-UVM` checks are advice: the code is legal, but Accellera UVM 2020.3.2 does not behave as the clause of [IEEE 1800.2-2020](https://standards.ieee.org/ieee/1800.2/7567/) states.

| Guide (Japanese) | What to review | Clauses |
|---|---|---|
| [`KL-TB-054`](guide/KL-TB-054.md) | A property or structure member is selected from a parenthesized expression, such as `(this.r).owner`. Excludes method calls such as `(x).get()`. Also inspects library code, so a macro expanded inside `uvm_pkg` is reported as external with `--external-dir`. | 1800-2023 A.8.4, A.8.5 |
| [`KL-UVM-025`](guide/KL-UVM-025.md) | A class outside `uvm_pkg` declares a method with the same name as a non-virtual method of a base class in `uvm_pkg`. A call through a base handle still runs the library method. Excludes static, local, built-in and constructor methods, and methods that a macro declares. | C.2.4.4.7, C.2.4.4.8, 5.5.2.9, 5.5.2.10 |
| [`KL-UVM-026`](guide/KL-UVM-026.md) | `reset_report_handler()` follows a severity-and-ID override, action or verbosity setting on the same object in the same statement list. Accellera 2020.3.2 keeps those settings. Stops tracking an object that is assigned between the calls. | 6.3.7, 6.3.8.3 |
| [`KL-UVM-027`](guide/KL-UVM-027.md) | An override of `uvm_component::end_of_elaboration_phase` calls `uvm_report_error`, directly or through a method of the same object. Accellera 2020.3.2 counts errors when the phase starts, so the run continues. Excludes `super` calls and branches that are constant false. | F.7.3.6 |
| [`KL-UVM-028`](guide/KL-UVM-028.md) | A class overrides `uvm_reg_cbs::encode` or `decode`. Accellera 2020.3.2 passes each callback a copy and discards the result. | 18.11.2.7, 18.11.2.8 |
| [`KL-UVM-029`](guide/KL-UVM-029.md) | Code refers to `THRIFTY` or `NEARBY` of `uvm_mem_mam`. The default allocation policy of Accellera 2020.3.2 does not read `mode` or `locality`. | 18.12.2.1, 18.12.2.2 |
| [`KL-UVM-030`](guide/KL-UVM-030.md) | A class overrides `uvm_run_test_callback::pre_abort`. Accellera 2020.3.2 calls it before the `pre_abort` methods of the components. | F.7.3.2 |

Only `KL-UVM-025` reads the library being analyzed. It is silent when that library declares the method virtual. The other five KL-UVM checks report the same code with any library, because the behavior they describe is not visible in declarations. Their findings describe the library, not a defect in the user code. If the library in use follows the clause, or the code does not depend on the difference, record a waiver. The KL-UVM checks skip code inside `uvm_pkg`.

<a name="issues"></a>

## Patterns from kirimasim's verification and issues

[Evaluation and reproduction](../EVALUATION.md#issues) · [Two RTL checks](../../examples/rtl-issues.toml) · [Thirteen TB checks](../../examples/tb-issues.toml)

These checks look for patterns that came up in the issues, specifications and regression tests of the [kirimasim](https://github.com/kurochan001/kirimasim) simulator. The pattern itself is legal or depends on the simulator, and the author can correct it in the source. All are opt-in advice. For example, use `--profile tb --check KL-TB-041` to select one. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/). The last column links the record where the pattern came up, pinned to revision `be8c90c` for specifications.

| Guide (Japanese) | What to review | Clauses | Record |
|---|---|---|---|
| [`KL-RTL-064`](guide/KL-RTL-064.md) | `always @*` or an edge-free event list reads an input and then waits at `#`, `@` or `wait`. A change during the wait does not start the block again. Excludes `#0`, signals read again after the wait and variables the process writes. | 9.4.2, 9.4.5 | [#128](https://github.com/kurochan001/kirimasim/issues/128) |
| [`KL-RTL-065`](guide/KL-RTL-065.md) | Two or more `always @*` blocks use one module variable as the index of a `for` loop and can start each other. Excludes indices declared in the loop or block and clocked processes. | 9.2.2.2.1, 9.4.2.2 | [A6](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/UNSPECIFIED_BEHAVIOR.md#L90) |
| [`KL-TB-041`](guide/KL-TB-041.md) | A task waits with `@` or `wait` on its own `input` argument, a copy that the caller cannot change. Excludes arguments the task writes, conditions with other signals, handles and events. | 13.5.1, 13.5.2 | [#1](https://github.com/kurochan001/kirimasim/issues/1) |
| [`KL-TB-042`](guide/KL-TB-042.md) | A task writes a constant to an `output` or `inout` argument, lets time pass and replaces it with another constant. The caller sees only the last value. Excludes arguments read in between and early exits. | 13.5 | [test](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/tests/suite/sched/named_fork_disable_always_before_start_event.sv#L22) |
| [`KL-TB-043`](guide/KL-TB-043.md) | `always_comb`, `always_latch` or `always @*` reads a variable through a class handle or virtual interface. A change of the member does not start the block. Excludes constants, methods that read no object state and handles assigned in the block. | 9.2.2.2.1, 25.9 | [#186](https://github.com/kurochan001/kirimasim/issues/186), [#410](https://github.com/kurochan001/kirimasim/issues/410) |
| [`KL-TB-044`](guide/KL-TB-044.md) | A task that can run more than once at a time uses `disable` on itself or on a block inside it, which ends every running call. Module and package tasks are reported only with two calls that can overlap. | 9.6.2 | [10.4](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/SCHEDULER_SPEC.md#L547) |
| [`KL-TB-045`](guide/KL-TB-045.md) | A `while (!$feof(fd))` loop ignores the result of its first read, so it runs once more after the last line. Excludes loops that test the result or `$feof` again, loops that end with the read for the next round and `$fscanf` formats that end in white space. | 21.3.4, 21.3.8 | [$feof](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/SYSTEM_TASKS.md#L375) |
| [`KL-TB-046`](guide/KL-TB-046.md) | An `initial` block gives a generated clock its first value while another process waits for that edge. The change from X counts as an edge. Excludes an initial value in the declaration. | 6.8, 9.4.2 | [D2](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/UNSPECIFIED_BEHAVIOR.md#L159) |
| [`KL-RAND-007`](guide/KL-RAND-007.md) | A `foreach` constraint reads the array at the loop variable plus or minus a constant without a condition on that variable. At the first or last element `randomize()` fails. | 18.5.7.1, 18.5.12 | [#211](https://github.com/kurochan001/kirimasim/issues/211) |
| [`KL-RAND-008`](guide/KL-RAND-008.md) | A constraint joins a null test and a member access of the same handle with `&&`. With a null handle `randomize()` fails instead of dropping the constraint. Excludes `if`, `->`, `\|\|` and `soft`. | 18.5.12 | [#179](https://github.com/kurochan001/kirimasim/issues/179), [#212](https://github.com/kurochan001/kirimasim/issues/212) |
| [`KL-RAND-009`](guide/KL-RAND-009.md) | A `dist` range with `:=` takes more than half of the total weight although its written weight is no higher than that of another item. Excludes ranges with equal weights and weights set at run time. | 18.5.3 | [#216](https://github.com/kurochan001/kirimasim/issues/216) |
| [`KL-RAND-010`](guide/KL-RAND-010.md) | Constraints give a random dynamic array or queue a lower size limit but no upper one. Limits added by a derived class or `randomize() with` are not seen. | 18.4 | [kirima-randomize-size](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/RANDOMIZE_SPEC.md#L93) |
| [`KL-COV-013`](guide/KL-COV-013.md) | `ignore_bins` or `illegal_bins` removes every value or transition of a bin. The empty bin leaves the coverage total. Excludes exclusions with `iff` or `with` and values set at run time. | 19.5.5, 19.5.6 | [exclusions](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L98) |
| [`KL-SVA-022`](guide/KL-SVA-022.md) | An implication directly under `assert`, `assume` or `cover property` has a pass action, which also runs on vacuous success. Excludes actions that are only an `if`, and designs that turn vacuous or pass actions off. | 16.14.1, 16.14.3, 16.14.8, 20.11 | [pass actions](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L35) |
| [`KL-SVA-023`](guide/KL-SVA-023.md) | `$assertoff` or `$assertkill` without arguments stops every assertion and nothing in the design turns them on again. Excludes conditional calls, calls that name a scope or type and calls right before `$finish`. | 20.11 | [tasks](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L77) |

`KL-TB-043` matters most for virtual interfaces. IEEE 1800-2023 25.9 does not allow such a read in an implicit sensitivity list, and some tools reject it. `KL-RAND-007` checks whether a condition uses the loop variable, not whether its bounds are right. `KL-RAND-009` reports a distribution that may be intended, so compare the total weights in the finding with the specification.

<a name="constant"></a>

## Comparisons decided by constants and X

[Evaluation and reproduction](../EVALUATION.md#constant) · [Two RTL checks](../../examples/rtl-constant.toml) · [One TB check](../../examples/tb-constant.toml)

These three forms come from examples in public code. The code is legal, but the rules for widths and X give a result that never changes or a number that differs from the one written. All are opt-in advice. Select one with `--profile rtl --check KL-RTL-070`. Clause numbers refer to [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/).

| Guide (Japanese) | What to review | Clauses |
|---|---|---|
| [`KL-RTL-070`](guide/KL-RTL-070.md) | `~` inverts a value after zeros extend it, as in `~cnt == 0`, and the upper bits alone decide the comparison. Follows values through `&`, `\|`, `^`, `?:` and casts. Excludes comparisons that depend on the other operand. | 11.4.8, 11.6.1. [Example](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_td_leaf.v#L914) |
| [`KL-RTL-071`](guide/KL-RTL-071.md) | Constant arithmetic such as `125_000_000 * 30` exceeds 32 bits and differs from the exact value. Excludes expressions calculated at a greater width, and masks such as `1 << 31` and `2**32 - 1` whose low 32 bits are correct. | 5.7.1, 11.6.1. [Example](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/arp.v#L50) |
| [`KL-TB-055`](guide/KL-TB-055.md) | An `inside` set or a `case … inside` item has a constant with X digits, or `'z`. A member with only X and Z matches any value. Excludes masks written with `?`. | 11.4.13, 12.5.4. [Example of a fix](https://github.com/lowRISC/opentitan/commit/db7b58618a904a9223fce5dd40d64997b26fba4f) |

`KL-RTL-070` and `KL-RTL-071` use the parameter values of each instance. `~cnt == 0` is silent in a configuration where `cnt` has 32 bits or more. `KL-RTL-071` leaves shifts reported by `slang/shift-count-overflow` to slang.

<a name="experiments"></a>

## Same-edge transfers (experimental, disabled by default)

[`--profile rtl --check KL-RTL-012`](guide/KL-RTL-012.md) checks distinct processes in one module triggered by the same edge of the same one-bit clock. It advises when a blocking writer updates the variable that another process reads into a different variable. Each process must contain a single unconditional whole-variable transfer of equal width with a single resolved driver per target.

In the [example](../../tests/cases/transfer.sv), let the old `stage` be 0 and `d` be 1. Depending on which process runs first, the scheduled value of `q` can be 0 or 1. See [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/), clause 4.7. For a pipeline that reads the prior value, consider a nonblocking write. Check latency and effects on other reads in the same time slot.

The [controls](../../tests/test_sequential.py) include opposite edges, different clocks, a nonblocking writer and a transfer within one process. Conditions, delays, selections, multiple statements or events and hierarchical transfers are outside this check. It cannot establish actual ordering or failure. Enabling it added no findings to either pinned RTL-only project.

## Partial asynchronous reset (experimental, off by default)

[`--profile rtl --check KL-RTL-013`](guide/KL-RTL-013.md) flags each register assigned only in the normal branch when the asynchronous reset branch of an `always_ff` writes a nonempty subset of the same registers. The [example](../../tests/cases/reset.sv) clears only `valid`. Omitting a data reset may be intentional if downstream logic ignores `q` until `valid` is asserted. The check never inserts assignments.

The clock and reset must be distinct one-bit signals. The top-level `if` must match the reset edge (`rst`, `!rst_n` or `~rst_n`). Both branches must use whole-variable nonblocking assignments driven by this process alone, with known constant reset values. Nested conditions, initialized targets, part selects, synchronous resets and downstream usage are outside the model. See the [controls](../../tests/test_sequential.py) and [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) §9.2.2.4. Resetting every register is a design decision.

## Early return before dropping an objection (experimental, off by default)

[`--profile tb --check KL-UVM-003`](guide/KL-UVM-003.md) checks a three-statement `run_phase` in a subclass of `uvm_pkg::uvm_component`. It marks the `return` in `phase.raise_objection(this);`, `if (stop_now) return;`, `phase.drop_objection(this);`. In the [example](../../tests/cases/objection.sv), check who drops the objection when `stop_now` is true. If the caller owns the entire lifetime, consider returning before the raise or dropping before the return.

Both calls must use the same `uvm_phase` formal argument, a default description and the default count of one. The guard must read a mutable one-bit member of the current instance directly. Other objects, phases, wrappers, nested branches, parallel processes and releases in other methods are outside the model. Reachability and runtime hangs remain unproven. In addition to the [controls](../../tests/test_objection.py), the positive case was checked against the actual declarations in Accellera UVM 2020.3.2 `uvm_phase.svh` and `uvm_component.svh`.

## Reading before a write after a conditional (experimental, off by default)

[`--profile rtl --check KL-RTL-014`](guide/KL-RTL-014.md) checks an `always_comb` starting with a conditional assignment without an `else`, followed by an unconditional write to the same variable. In the [example](../../tests/cases/conditional.sv), `en` at 0 skips `y = d`. Then `y = y ^ mask` reads the RHS before updating the LHS. The finding points to the first read and links the condition, skipped assignment and first write on that path. When considering a default of zero, check whether the mask should apply to that default.

The check follows a simple one-bit guard and blocking assignments to whole variables. Supported right-hand sides use names, integer literals and bitwise operations. Earlier defaults, additional branches, calls and partial assignments are outside this model. If there is no subsequent write, the original latch diagnostic remains. Reachability of the zero branch and actual failures remain unproven. See the [controls](../../tests/test_optional.py) and [matrix](../../tests/test_paths.py).
