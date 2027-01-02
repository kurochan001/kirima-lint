# KL-SVA-008　非重複含意と追加の遅延

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

`|=>` は前件が終わった次のサンプルで後件を開始します。さらに `##1` があると、`b` を見るのは前件の終端から 2 サンプル後です。

![追加遅延あり → t で a が成立 → t+1 で後件開始 → t+2 で b を検査。追加遅延なし → t で a が成立 → t+1 で後件開始 → t+1 で b を検査。ここでの t は前件の終端です。複数サイクルの前件では開始点と異なります。](figures/KL-SVA-008.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assert property (@(posedge clk) a |=> ##1 b);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-008 --lang ja demo.sv
```

**2 行 41 列** に `KL-SVA-008` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 次のサンプルを調べる | 後件の先頭の遅延を外します。対照例では判定が 1 サンプル早まります。 |
| 2 サンプル後を調べる | 元の記述を保ち、仕様の起点が前件の終端であることを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assert property (@(posedge clk) a |=> ##1 b);
+  assert property (@(posedge clk) a |=> b);
 endmodule
```

## 検出範囲と根拠

明示クロックの `assert property` で非重複含意の後件が遅延で始まる形を扱います。範囲遅延と、その省略形 `##[+]`・`##[*]` も上下限に 1 を足し、上限が `$` のときは JSON の `offsetMax` が `null` になります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `delayMax` | `1` |
| `delayMin` | `1` |
| `disableIff` | `false` |
| `implication` | `"\|=>"` |
| `offsetMax` | `2` |
| `offsetMin` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9、16.12 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_timing.cpp) · [回帰試験](../../../tests/test_sva_timing.py)

---

[← KL-SVA-007](KL-SVA-007.md) · [索引](README.md) · [KL-SVA-009 →](KL-SVA-009.md)
