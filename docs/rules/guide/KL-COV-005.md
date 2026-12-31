# KL-COV-005　全符号を除外するカバー

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`tb` · `--check` · **助言**

2 ビット値のすべてを論理等価で比較し、そのどれにも等しくないことを要求しています。X/Z があっても、すべての比較が偽に確定することはありません。通常の `case` の `default` と差が生じます。

![既知の値 → 0、1、2、3 → どれかに一致 → 否定すると偽。未知を含む値 → 例として 0X → 比較に X が残る → 真に確定しない。default へ入った回数と、論理比較のカバー成立回数は一致しない場合があります。](figures/KL-COV-005.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, input logic [1:0] q);
  cp_other: cover property (@(posedge clk)
    !(q == 2'd0 || q == 2'd1 || q == 2'd2 || q == 2'd3));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-005 --lang ja demo.sv
```

**3 行 46 列** に `KL-COV-005` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 予約した符号を測る | 対照例は値 3 を許し、既知の値で目標を満たせるようにします。 |
| X/Z の混入を測る | `$isunknown(q)` などで未知値の観測を明示します。シミュレーションと形式検証の値の扱いを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic clk, en, input logic [1:0] q);
   cp_other: cover property (@(posedge clk)
-    !(q == 2'd0 || q == 2'd1 || q == 2'd2 || q == 2'd3));
+    !(q == 2'd0 || q == 2'd1 || q == 2'd2));
 endmodule
```

## 検出範囲と根拠

幅 12 ビット以下の符号なし変数やネットについて、否定した等値比較の論理和や不等式の論理積で除外した符号を数えます。ワイルドカード比較やケース等価は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `excludedValues` | `4` |
| `signal` | `"q"` |
| `width` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、12.5、16.14 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_cover.cpp) · [回帰試験](../../../tests/test_unr_cover.py)

---

[← KL-COV-004](KL-COV-004.md) · [索引](README.md) · [KL-COV-006 →](KL-COV-006.md)
