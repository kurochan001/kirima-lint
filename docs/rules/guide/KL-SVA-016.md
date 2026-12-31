# KL-SVA-016　検証条件と同じ内容を前提に指定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

`cnt < 3` を仮定すると、この条件を破る入力や状態はフォーマル検証の対象から外れます。同じ条件のアサーションが通っても、その前提を外した設計が条件を守るとはいえません。

![同じ条件を仮定 → cnt が 3 → 前提を満たさない → 違反を探索しない。前提を外す → cnt が 3 → 検査に到達 → 違反を検出。到達可能な状態を前提で狭めすぎていないか確認します](figures/KL-SVA-016.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [2:0] cnt);
  bound: assume property (@(posedge clk) cnt < 3);
  check_bound: assert property (@(posedge clk) cnt < 3);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-016 --lang ja demo.sv
```

**3 行 3 列** に `KL-SVA-016` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 設計の性質を確かめる | 同一の前提を外して再検証します。新たに現れた反例を確認します。 |
| 環境の契約を表す | 役割ごとに検証する構成を分けます。上位では契約を満たすことを検査します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,3 @@
 module demo(input logic clk, input logic [2:0] cnt);
-  bound: assume property (@(posedge clk) cnt < 3);
   check_bound: assert property (@(posedge clk) cnt < 3);
 endmodule
```

## 検出範囲と根拠

同じモジュール直下の前提とアサーションで、クロック、エッジ、単純な無効化条件、時間演算子を含む構文木が一致するものを示します。一般的な論理等価性の判定は行いません。`disableIff` は式に直接書いた `disable iff` の有無を示します。モジュールの `default disable iff` はこの値に含みません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `disableIff` | `false` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_sva.cpp) · [回帰試験](../../../tests/test_series_sva.py)

---

[← KL-SVA-015](KL-SVA-015.md) · [索引](README.md) · [KL-COV-001 →](KL-COV-001.md)
