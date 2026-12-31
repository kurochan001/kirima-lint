# KL-SVA-014　多ビット信号に対するエッジ検出

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

`$rose` と `$fell` が調べるのは最下位ビットです。`logic [0:3] data` では `data[3]` です。ほかのビットだけが変化しても、立ち上がりや立ち下がりとして検出されません。

![$rose(data) → 0000 から 1000 → 右端は 0 のまま → 偽。$changed(data) → 0000 から 1000 → 左端が変化 → 真。添字が昇順でも最下位ビットは宣言の右端です](figures/KL-SVA-014.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [0:3] data);
  edge_check: assert property (@(posedge clk) $rose(data));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-014 --lang ja demo.sv
```

**2 行 53 列** に `KL-SVA-014` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 特定の 1 ビットを監視する | 対象の添字を明示します。対照例は最下位ビットを明記し、元の意味を保ちます。 |
| どれかのビットの変化を検出する | `$changed(data)` は立ち下がりも含む変化を検出します。どれかの立ち上がりだけが必要ならビットごとに条件を書きます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, input logic [0:3] data);
-  edge_check: assert property (@(posedge clk) $rose(data));
+  edge_check: assert property (@(posedge clk) $rose(data[3]));
 endmodule
```

## 検出範囲と根拠

定数を除く複数ビットの整数式が対象です。単一ビットの選択やリダクションの結果は除きます。宣言の右端を特定できる単純なベクトルでは添字も表示します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `function` | `"$rose"` |
| `lsbIndex` | `3` |
| `signal` | `"data"` |
| `width` | `4` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9.3 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_sva.cpp) · [回帰試験](../../../tests/test_series_sva.py)

---

[← KL-SVA-013](KL-SVA-013.md) · [索引](README.md) · [KL-SVA-015 →](KL-SVA-015.md)
