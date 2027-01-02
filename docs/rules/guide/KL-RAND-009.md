# KL-RAND-009　範囲全体の重みを膨らませる :=

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`:=` は、範囲の中の値それぞれに重みを与えます。`[1:255] := 50` の合計は 255 × 50 = 12,750 です。0 が選ばれる割合は半分ではなく、256 回に 1 回ほどになります。

![:= を使う → 0 の重み 50 → 範囲は 12,750 → 0 はまれ。:/ を使う → 0 の重み 50 → 範囲全体で 50 → 0 が約半分。:/ は、書いた重みを範囲の中の値で分け合います](figures/KL-RAND-009.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class frame;
    rand bit [7:0] gap;
    constraint mix {
      gap dist {0 := 50, [1:255] := 50};
    }
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-009 --lang ja demo.sv
```

**5 行 26 列** に `KL-RAND-009` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 範囲をひとまとまりとして重み付けする | `:/` を使います。 |
| すべての値を同じ割合で選ぶ | 範囲を一つにまとめるか、`dist` を `inside` に置き換えると意図が伝わります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   class frame;
     rand bit [7:0] gap;
     constraint mix {
-      gap dist {0 := 50, [1:255] := 50};
+      gap dist {0 := 50, [1:255] :/ 50};
     }
   endclass
 endmodule
```

## 検出範囲と根拠

`:=` を付けた範囲だけで重みの半分を超えるのに、書いた重みは別の項目以下である場合を調べます。書いた重みが同じ範囲同士は、一様な分布の可能性があるため除きます。重みや範囲が実行時に決まる場合、重みを省いた項目がある場合も除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `otherWeight` | `50` |
| `range` | `"[1:255]"` |
| `rangeWeight` | `12750` |
| `values` | `255` |
| `weight` | `50` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18.5.3 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rand.cpp) · [回帰試験](../../../tests/test_issues_rand.py)

---

[← KL-RAND-008](KL-RAND-008.md) · [索引](README.md) · [KL-RAND-010 →](KL-RAND-010.md)
