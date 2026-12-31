# KL-SVA-007　同じエッジで矛盾する前提

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

同じサンプルで `rst_n` に 1 と 0 を同時に要求しています。クロックが進む想定で、この二つの制約を両立できるか確認します。

![同じサンプル → 前提 1 は 1 → 前提 2 は 0 → 両立しない。区間を分ける → 初回は 0 → 解除後は 1 → 順番に満たす。初期値がある場合は、最初のクロックまでに変化しないかも調べます。](figures/KL-SVA-007.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assume property (@(posedge clk) rst_n);
  assume property (@(posedge clk) !rst_n);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-007 --lang ja demo.sv
```

**3 行 35 列** に `KL-SVA-007` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 通常時だけを調べる | リセットを要求する制約を外し、通常時の入力が可能か確認します。 |
| 最初にリセットをかける | 初回とそれ以降の条件を分け、解除までの波形を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,3 @@
 module demo(input logic clk, rst_n, a, b, c);
   assume property (@(posedge clk) rst_n);
-  assume property (@(posedge clk) !rst_n);
 endmodule
```

## 検出範囲と根拠

同じエッジで無条件に矛盾する前提は 1 組を報告します。`!at_start || !rst_n` と `rst_n` のように、宣言時に 1 に初期化した変数を使う形は、最初のサンプルまで初期値を保った場合に限る助言です。値の保持は証明しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `forbidden` | `["!rst_n"]` |
| `target` | `"assumption"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_constraints.cpp) · [回帰試験](../../../tests/test_sva_constraints.py)

---

[← KL-SVA-006](KL-SVA-006.md) · [索引](README.md) · [KL-SVA-008 →](KL-SVA-008.md)
