# KL-TB-003　長さの異なる文字列を条件演算で表示

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · 既定 · **助言**

`"YES"` は 3 バイト、`"NO"` は 2 バイトです。この条件式では文字列リテラルを整数として扱い、24 ビットにそろえます。短い側に補われる上位バイトが `%s` 表示で余白になるため、見かけの語が同じでも比較に影響します。

![左が YES、右が NO。短い語を選んだときのバイト数に注目。整数として → NO は 16 ビット → 24 ビットへ拡張 → 3 バイトの枠。string 型 → NO は 2 バイト → 文字列を選択 → 2 バイトのまま。](figures/KL-TB-003.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic sel);
  initial $write("%s", sel ? "YES" : "NO");
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja demo.sv
```

**2 行 28 列** に `KL-TB-003` が 1 件（`advice`、終了値 `0`）。関連位置は書式指定子（2 行 19 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 元の語の長さを保つ | 対照例で両方を `string` に変換し、整数としての幅合わせを避けます。区切り文字を含む機械処理用ログでは前後の空白も比較します。 |
| 表示列をそろえる | 語を選んでから書式で幅を指定します。長い候補を追加した場合にも既存の列が崩れないか確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic sel);
-  initial $write("%s", sel ? "YES" : "NO");
+  initial $write("%s", sel ? string'("YES") : string'("NO"));
 endmodule
```

**確認方法**　両端に角括弧などの目印を付け、`[NO]` と `[ NO]` を区別して期待文字列を決めます。

## 検出範囲と根拠

- **検出条件**　リテラル書式の既定幅 `%s` に、長さの違う文字列リテラル同士の条件式を渡し、整数の幅合わせが起きる場合。`leftBytes`、`rightBytes` と `packedWidth` は単位が違います。
- **対象外・限界**　等長、定数で結果が決まる条件、文字列型の分岐。多バイト文字の画面上の表示幅までは判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 書式 | `format` | `%s` |
| 左のバイト数 | `leftBytes` | `3` |
| 幅合わせ後のビット数 | `packedWidth` | `24` |
| 右のバイト数 | `rightBytes` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.9、6、11.4、21 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#formats) · [実装](../../../src/format.cpp) · [回帰試験](../../../tests/test_tb.py)

## 関連規則

[KL-TB-002　exists() の 1 ビット相当の結果を長く表示](KL-TB-002.md) · [KL-RTL-006　選択信号が X のときの if と条件演算子](KL-RTL-006.md)

---

[← KL-TB-002](KL-TB-002.md) · [索引](README.md) · [KL-TB-004 →](KL-TB-004.md)
