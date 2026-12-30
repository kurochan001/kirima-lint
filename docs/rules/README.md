# Initial rule decisions and tests

[日本語](README.ja.md) · [Plan](../PLAN.md) · [Cases](../../tests/cases/) · [JSON schema](../../schemas/report.schema.json)

## Shared decisions

- Default to SystemVerilog 2023. Select Verilog 2005 or SystemVerilog 2017 explicitly. The default profile is `rtl`. Use `tb` for verification checks. Unclassified input in `mixed` receives only common analysis.
- All four rules are warnings. Use high confidence for resolved types and declarations and medium for assumptions about runtime settings or paths. Language selection must preserve verdicts and positions. Lines and UTF-8 byte columns start at one. Prefer macro call sites and retain the original location.
- New warnings or errors fail the gate. Exit with 0 on success, 1 on completed policy failure, 2 on configuration, input, syntax or elaboration failure, and 3 on internal or requested external check failure. The highest applicable code wins. Incomplete runs set both `complete` and `clean` to false.
- Analyze each example as a separate top. Check for extra findings, location changes and misses. Add standard clause numbers after verification.

## KL-RTL-001

Flag `>>>` when a part-select from a signed integral value leaves its left operand unsigned. Retain the declaration and select locations. Merge `unsigned-arith-shift` for that operation. Exclude signed casts after selection and logical shifts. Keep only the compiler diagnostic if the original value is unsigned. With a low byte of 0x80, check whether 0x40 or 0xc0 is intended.

## KL-TB-001

Flag `!=` with a four-state integral operand when it forms the entire condition of an `if` directly calling `$error` or `$fatal` on true. Exclude two-state pairs, `!==` and combined conditions with unknown checks. Test both operands with `$isunknown` to reject all X/Z values. Consider `!==` to accept identical X/Z bits. General proofs about earlier guards require separate path analysis.

## KL-RAND-001

Flag built-in `randomize()` calls in immediate assert conditions. Skipping expression evaluation can remove stimulus. Exclude checks on saved results and calls confined to action blocks. Distinguish retry from termination on failure.

## KL-RAND-002

Flag inline equality constraints where both names resolve to the same member and shadow a same-named declaration at the call site. Keep both operands and both declarations. Merge paired `randomize-var-shadow` diagnostics. Exclude distinct references using `local::` and cases without an outer declaration. Recheck satisfiability after a change.
