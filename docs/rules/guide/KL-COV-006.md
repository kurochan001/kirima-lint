# KL-COV-006　同じ条件を測る別名のカバー

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`tb` · `--check` · **助言**

一方は状態、もう一方は遷移を測る名前でも、クロックと式が同じなら同じサンプルで成立します。同じ条件を異なる測定点の目印にする設計もあります。

![同じ条件 → q は 1 → en は 0 → 両方とも未達。条件を分ける → q は 1 → en は 0 → 状態だけ成立。ラベル数と独立した刺激条件の数を分けて読みます。](figures/KL-COV-006.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, input logic [1:0] q);
  cp_state: cover property (@(posedge clk) en && q == 2'd1);
  cp_arc: cover property (@(posedge clk) en && q == 2'd1);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-006 --lang ja demo.sv
```

**3 行 3 列** に `KL-COV-006` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 行と遷移を同じ条件で確認する | 両方のラベルを保ち、どの測定点に対応するか記録します。 |
| 状態の滞在と遷移を別に見る | 対照例では状態の検査だけから `en` を外します。停止中の滞在も含まれるようになります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic clk, en, input logic [1:0] q);
-  cp_state: cover property (@(posedge clk) en && q == 2'd1);
+  cp_state: cover property (@(posedge clk) q == 2'd1);
   cp_arc: cover property (@(posedge clk) en && q == 2'd1);
 endmodule
```

## 検出範囲と根拠

同一モジュール直下の名前付き `cover property` で、同じエッジと束縛済みの単純な式を比較します。無効化、関数呼び出し、時間をまたぐ列、別階層、論理的な式変形は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `firstLabel` | `"cp_state"` |
| `label` | `"cp_arc"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_labels.cpp) · [回帰試験](../../../tests/test_unr_labels.py)

---

[← KL-COV-005](KL-COV-005.md) · [索引](README.md) · [KL-COV-007 →](KL-COV-007.md)
