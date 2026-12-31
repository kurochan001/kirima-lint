# KL-RAND-003　dist の負の重み

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

`dist` は重みを符号なしで解釈します。32 ビットの −1 は 4,294,967,295 となり、他の項との相対的な重みが大きく変わります。

![負の定数 → −32'sd1 → 符号なし解釈 → 4,294,967,295。重み 0 → 32'sd0 → 符号なし解釈 → 0。幅と符号を確認してから、重みの比率を判断します。](figures/KL-RAND-003.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  class request;
    rand bit [2:0] code;
    constraint weights { code dist { 2 := -32'sd1, 3 := 5 }; }
  endclass
  request r = new;
  initial if (!r.randomize()) $error;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-003 --lang ja demo.sv
```

**4 行 43 列** に `KL-RAND-003` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 選んでほしくない | 重みを 0 にします。他の制約と合わせて解が残るか確認します。 |
| 強く優先する | 意図する比率を正の整数で示します。分布全体や実際の出現回数は個別の重みだけでは決まりません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module m;
   class request;
     rand bit [2:0] code;
-    constraint weights { code dist { 2 := -32'sd1, 3 := 5 }; }
+    constraint weights { code dist { 2 := 32'sd0, 3 := 5 }; }
   endclass
   request r = new;
   initial if (!r.randomize()) $error;
```

## 検出範囲と根拠

制約の `:=` または `:/` で負と確定する符号付き定数が対象です。非定数、符号なしの式、0、正数、未知値は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `operator` | `":="` |
| `unsignedValue` | `"4294967295"` |
| `width` | `32` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18.5.3 節 · [実装](../../../src/expression_pitfalls.cpp) · [回帰試験](../../../tests/test_expression_pitfalls.py)

---

[← KL-RAND-002](KL-RAND-002.md) · [索引](README.md) · [KL-RAND-004 →](KL-RAND-004.md)
