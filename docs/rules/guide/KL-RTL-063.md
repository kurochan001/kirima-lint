# KL-RTL-063　代入先より狭いストリームの左詰め

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`rtl` · `--check` · **助言**

通常の代入では、狭い値は右に寄せられ、上位側が拡張されます。ストリーミング連結は逆で、値が**左詰め**になり、下位側に 0 が入ります。`data = 8'h01` を反転した `80` は、`word` の最上位バイトに入ります。

![直接代入 → data = 01 → 反転して 80 → 80000000。同じ幅を経由 → data = 01 → 反転して 80 → 00000080。16 進表記。幅の差は、ストリーミング連結では下位側の 0 になります](figures/KL-RTL-063.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] data, output logic [31:0] word);
  assign word = {<<{data}};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-063 --lang ja demo.sv
```

**2 行 17 列** に `KL-RTL-063` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 下位側に値を置く | ストリームと同じ幅の変数に受け、上位側へ必要な数の 0 をつなぎます。 |
| 上位側に値を置く | 意図どおりです。`{reversed, 24'b0}` のように 0 を書くと、配置が読み手に伝わります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,5 @@
 module demo(input logic [7:0] data, output logic [31:0] word);
-  assign word = {<<{data}};
+  logic [7:0] reversed;
+  assign reversed = {<<{data}};
+  assign word = {24'b0, reversed};
 endmodule
```

## 検出範囲と根拠

固定幅のストリームを、それより広い固定幅の変数やネットへ直接代入する箇所を調べます。`>>` と `<<` の両方と、広い型への明示的な変換が対象です。キューや動的配列を含むストリームと代入先、左辺に書いたストリーミング連結は除きます。狭い代入先は slang がエラーにします。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `streamWidth` | `8` |
| `targetWidth` | `32` |
| `zeroBits` | `24` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.14 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_rtl.cpp) · [回帰試験](../../../tests/test_semantics_rtl.py)

---

[← KL-RTL-062](KL-RTL-062.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
