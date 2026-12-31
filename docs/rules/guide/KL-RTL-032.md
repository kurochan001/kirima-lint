# KL-RTL-032　連結内で消える桁上がり

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`rtl` · `--check` · **警告**

`{a + b}` では加算の幅が連結の内側で決まります。8 ビットの 255 と 1 を足すと、9 ビットへ拡張する前に 0 になります。

![連結あり → 255 + 1 → 8 bit で加算 → 9 bit の 0。直接代入 → 255 + 1 → 9 bit で加算 → 9 bit の 256。結果の幅を広げる時点が違います。](figures/KL-RTL-032.svg)

## 検出例

`demo.sv`

```systemverilog
module m(input wire logic [7:0] a, b, output logic [8:0] result);
  assign result = {a + b};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-032 --lang ja demo.sv
```

**2 行 19 列** に `KL-RTL-032` が 1 件（`warning`、終了値 `1`）。 同じ演算の `slang/width-expand` を統合したため、元の警告の重大度を保ちます。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 桁上がりも使う | 直接代入するか、加算の前に片方のオペランドを広げます。 |
| 下位だけを使う | 必要幅の中間信号を用意し、どこで上位ビットを捨てるのか示します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module m(input wire logic [7:0] a, b, output logic [8:0] result);
-  assign result = {a + b};
+  assign result = a + b;
 endmodule
```

## 検出範囲と根拠

符号なしの単純な 2 項を足し、単一要素の連結でより広い値に代入する形に限ります。明示キャスト、複数要素、符号付き演算は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `fromWidth` | `8` |
| `leftWidth` | `8` |
| `requiredWidth` | `9` |
| `rightWidth` | `8` |
| `sumWidth` | `8` |
| `toWidth` | `9` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.6.1 節 · [実装](../../../src/expression_pitfalls.cpp) · [回帰試験](../../../tests/test_expression_pitfalls.py)

---

[← KL-RTL-031](KL-RTL-031.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
