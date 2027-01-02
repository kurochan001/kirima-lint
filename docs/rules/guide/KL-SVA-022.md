# KL-SVA-022　空成立でも実行されるパス動作

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`req |-> ##1 gnt` は、`req` が 0 のときも空成立として成功します。パス動作はその成功でも実行されるため、`hits` は要求のないサイクルでも増え、実際の応答数より多くなります。

![assert の動作 → req が 0 → 空成立で成功 → hits が増える。cover で測る → req が 0 → 系列は不成立 → hits はそのまま。実際の成立は、含意を使わないシーケンスで数えます](figures/KL-SVA-022.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, req, gnt);
  int hits;
  check: assert property (@(posedge clk) req |-> ##1 gnt)
    hits++;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-022 --lang ja demo.sv
```

**4 行 5 列** に `KL-SVA-022` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 要求に応答した回数を数える | `cover property (req ##1 gnt)` のように、含意を使わずに測ります。 |
| パス動作から空成立だけを外す | `$assertvacuousoff` を呼びます。対象のアサーションを引数で絞れます。 |
| 評価した回数を数える | 空成立を含むことを、変数名やコメントで示します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,6 @@
 module demo(input logic clk, req, gnt);
   int hits;
-  check: assert property (@(posedge clk) req |-> ##1 gnt)
+  check: assert property (@(posedge clk) req |-> ##1 gnt);
+  seen: cover property (@(posedge clk) req ##1 gnt)
     hits++;
 endmodule
```

## 検出範囲と根拠

`assert`、`assume`、`cover property` の最上位が `|->` か `|=>` で、空でないパス動作がある場合を調べます。クロック、`disable iff`、名前付きプロパティの中も見ます。条件文だけのパス動作、前件が常に真の定数である場合、設計内で空成立かパスの動作を止めている場合は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `directive` | `"assert"` |
| `operator` | `"|->"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14.1、16.14.3、16.14.8、20.11 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_sva.cpp) · [回帰試験](../../../tests/test_issues_sva.py)

---

[← KL-SVA-021](KL-SVA-021.md) · [索引](README.md) · [KL-SVA-023 →](KL-SVA-023.md)
