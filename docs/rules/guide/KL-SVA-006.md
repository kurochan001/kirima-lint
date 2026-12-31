# KL-SVA-006　前提が除外するカバー目標

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

割り込みのセットとクリアを同時に与えて優先順位を確認する例です。前提がその組み合わせを除外すると、試行回数を増やしてもカバーは成立しません。

![同時入力の禁止 → rst_n が 1 → a と b は両立不可 → 目標に届かない。片方だけ入力 → rst_n が 1 → a が 1、b が 0 → 前提と両立。目標を変えると測定対象も変わります。元の要求を満たすか確認してください。](figures/KL-SVA-006.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assume property (@(posedge clk) !(rst_n && a && b));
  cover property (@(posedge clk) rst_n && a && b);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-006 --lang ja demo.sv
```

**3 行 34 列** に `KL-SVA-006` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同時入力を検証する | 制約を外せる専用の検証環境を用意し、両方の入力が立つことを確認します。 |
| 同時入力は禁止する | 制約を保ち、許される組み合わせを別の目標で測ります。対照例では `b` が 0 のケースを測ります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic clk, rst_n, a, b, c);
   assume property (@(posedge clk) !(rst_n && a && b));
-  cover property (@(posedge clk) rst_n && a && b);
+  cover property (@(posedge clk) rst_n && a && !b);
 endmodule
```

## 検出範囲と根拠

同一エッジでの 1 ビット信号の必須条件を比較します。否定した論理積は全項を解釈でき、目標が全項を必要とする場合に限ります。内部状態を解析しないため、未検出でも到達できるとは限りません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `forbidden` | `["rst_n", "a", "b"]` |
| `target` | `"cover"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_constraints.cpp) · [回帰試験](../../../tests/test_sva_constraints.py)

---

[← KL-SVA-005](KL-SVA-005.md) · [索引](README.md) · [KL-SVA-007 →](KL-SVA-007.md)
