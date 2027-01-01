# KL-TB-031　X の出力を通す上限判定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`tb` · `--check` · **助言**

大小比較の片側が X なら、結果も X です。`if` は X を偽として扱うため、出力が壊れていても不合格の分岐に入りません。許容誤差の判定のように `>` だけで合否を決める試験で見落とします。

![y > limit だけ の場合は 合格 → 不合格 → 合格　見逃し。X も不合格 の場合は 合格 → 不合格 → 不合格。上限 limit は 5 です。](figures/KL-TB-031.svg)

## 検出例

`demo.sv`

```systemverilog
module model(input logic clk, input logic [7:0] x, output logic [7:0] y);
  always_ff @(posedge clk) y <= x + 8'd1;
endmodule

module demo(input logic clk, input logic [7:0] x, limit);
  logic [7:0] y;
  model dut(.clk, .x, .y);
  always @(posedge clk)
    if (y > limit) $error("above the limit");
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-031 --lang ja demo.sv
```

**9 行 9 列** に `KL-TB-031` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 出力が必ず既知の値になる | 比較の前に `$isunknown` で不合格にします。`^y === 1'bx` でも同じ判定ができます。 |
| 有効信号が 1 のときだけ値が決まる | 有効信号と組み合わせ、有効な期間の X だけを不合格にします。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,10 +1,10 @@
 module model(input logic clk, input logic [7:0] x, output logic [7:0] y);
   always_ff @(posedge clk) y <= x + 8'd1;
 endmodule
 
 module demo(input logic clk, input logic [7:0] x, limit);
   logic [7:0] y;
   model dut(.clk, .x, .y);
   always @(posedge clk)
-    if (y > limit) $error("above the limit");
+    if ($isunknown(y) || y > limit) $error("above the limit");
 endmodule
```

## 検出範囲と根拠

インスタンスの 4 値出力、またはそこからブロッキング代入で作った 4 値の変数を大小比較し、真のときに `$error`、`$fatal` か、それらを呼ぶ task に進む `if` を調べます。同じ出力を `$isunknown` で調べるか、別の値と `===`、`!==` で比べる箇所があれば指摘しません。出力の写しとの比較は両辺が X になるため、確認とはみなしません。等号の比較は [KL-TB-001](KL-TB-001.md) が扱います。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `compared` | `"y"` |
| `operator` | `">"` |
| `signal` | `"y"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.4、12.4 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_tb.cpp) · [回帰試験](../../../tests/test_handbook_tb.py)

---

[← KL-TB-030](KL-TB-030.md) · [索引](README.md) · [KL-TB-032 →](KL-TB-032.md)
