# KL-COV-012　起動時のリセットだけで成立する cover

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`tb` · `--check` · **助言**

どの試験も最初にリセットをかけます。リセットとその解除だけを条件にした `cover` は、動作中のリセットを一度も試さなくても成立します。達成率は 100% になり、試験の不足に気付けません。

![!rst_n ##1 rst_n の場合は 成立　誤解 → 成立 → 起動したこと。busy から始める の場合は 不成立 → 成立 → 動作中に試した。Verilator 5.052 と 5.054 で、両方の波形を実行した結果です。](figures/KL-COV-012.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, start, output logic busy);
  always_ff @(posedge clk)
    if (!rst_n) busy <= 1'b0;
    else if (start) busy <= 1'b1;
  cover property (@(posedge clk) !rst_n ##1 rst_n);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-012 --lang ja demo.sv
```

**5 行 34 列** に `KL-COV-012` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 動作中のリセットを測る | 直前に通常動作をしていたことを条件に加えます。 |
| リセットの解除だけを確かめる | この規則を選ばず、`cover` の名前で起動時も含むことを示します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, rst_n, start, output logic busy);
   always_ff @(posedge clk)
     if (!rst_n) busy <= 1'b0;
     else if (start) busy <= 1'b1;
-  cover property (@(posedge clk) !rst_n ##1 rst_n);
+  cover property (@(posedge clk) busy ##1 !rst_n ##1 rst_n);
 endmodule
```

## 検出範囲と根拠

モジュール内のレジスタが使うリセットを見つけ、有効な値だけ、または有効から解除への変化だけで成立する `cover property`、`cover sequence`、クロック同期の即時 `cover` を調べます。ほかの信号を条件に含む場合、解除状態から始まる場合、`disable iff` がある場合は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `activeLow` | `true` |
| `form` | `"release"` |
| `reset` | `"rst_n"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14.3 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_tb.cpp) · [回帰試験](../../../tests/test_handbook_tb.py)

---

[← KL-COV-011](KL-COV-011.md) · [索引](README.md) · [KL-COV-013 →](KL-COV-013.md)
