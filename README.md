# kirima-lint

We use AI to assist development. People decide specifications and acceptance. [AI policy](AI_POLICY.md)

Do not run, compare, reverse engineer or inspect commercial simulators or other commercial programs for comparison or verification, or ask others to do so. Do not use or post their output or diagnostics, including third-party results, anonymized summaries, attachments or links.

[Development plan](docs/PLAN.md) · [VS Code integration plan](docs/PLAN.md#vscode-plan) · [日本語](README.ja.md) · [開発計画](docs/PLAN.ja.md)

kirima-lint is a proposed static analysis tool for synthesizable Verilog and SystemVerilog RTL and for SystemVerilog testbenches. It will flag code that compiles but can produce an unintended result or let a test miss a failure.

**The project is at the specification stage (P0).** There is no executable release or installation procedure yet. The diagnostics below are proposals.

## When would it help?

Consider this comparison in a scoreboard.

```systemverilog
if (got != exp) $error("mismatch");
```

If `got` is `8'b0000_000x` and `exp` is `8'b0000_0000`, the comparison returns X and the test reports no error. **Should any X or Z fail the check, or should identical X or Z values in corresponding bits match?** The answer determines whether to add an explicit `$isunknown` check or use `!==` alone.

## First four proposed diagnostics

| ID | Code to examine | What the diagnostic should explain |
|---|---|---|
| `KL-RTL-001` | `sample[7:0] >>> 1` | Where a part-select loses the signedness of its source |
| `KL-TB-001` | `if (got != exp)` | Which four-state inputs can bypass the error report |
| `KL-RAND-001` | `assert (tr.randomize())` | How skipping assertion expression evaluation can also remove stimulus |
| `KL-RAND-002` | `randomize() with { addr == addr; }` | Why both operands refer to the same member and ignore the caller's value |

The first prototype will cover the RTL shift and the testbench comparison. The plan is to reuse slang diagnostics, add optional slang-tidy checks and implement dedicated rules where needed. Findings with a common cause should explain the evidence and possible remedies in English and Japanese.

The [development plan](docs/PLAN.md) includes the four examples, synthesis and verification policies, milestones P0 through P7, tests for false positives and proposed integrations with VS Code, regression testing and AI review.

The [plan for common pitfalls](docs/PITFALLS.md) prioritizes 29 cases and gives controls for avoiding false positives.

## License

Copyright (c) 2026 The kirima-lint Authors

Unless otherwise noted, kirima-lint is licensed under the [Apache License 2.0 with LLVM Exceptions](LICENSE) (`Apache-2.0 WITH LLVM-exception`). An [English reading copy](LICENSE.md) and an [unofficial Japanese translation](LICENSE.ja.md) are also available.
