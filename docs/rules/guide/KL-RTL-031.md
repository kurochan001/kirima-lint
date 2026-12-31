# KL-RTL-031　unpacked 配列の逆向きの添字

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`rtl` · `--check` · **助言**

同じ要素数の固定長 unpacked 配列を名前どうしで一括代入すると、最外次元の宣言が逆向きでも左から順に値が移ります。下の例では `src[0]` が `dst[3]` に入ります。

![逆向き → src[0] … src[3] → 左端から代入 → dst[3] … dst[0]。同じ向き → src[0] … src[3] → 左端から代入 → dst[0] … dst[3]。配列の添字が等しいかどうかは、要素の対応を決めません。](figures/KL-RTL-031.svg)

## 検出例

`demo.sv`

```systemverilog
module m(input wire logic [7:0] src [0:3], output logic [7:0] dst [3:0]);
  assign dst = src;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-031 --lang ja demo.sv
```

**2 行 16 列** に `KL-RTL-031` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 番号をそろえる | 両配列の宣言方向を合わせるか、要素ごとに同じ添字で代入します。 |
| 左からの順番を保つ | 一括代入のまま両端の値を確認します。インターフェースの添字を変えると利用側にも影響します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
-module m(input wire logic [7:0] src [0:3], output logic [7:0] dst [3:0]);
+module m(input wire logic [7:0] src [0:3], output logic [7:0] dst [0:3]);
   assign dst = src;
 endmodule
```

## 検出範囲と根拠

向きが同じ配列、スライス、要素ごとの代入は除きます。packed ベクタは KL-RTL-008 で調べます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `source` | `"src"` |
| `sourceRange` | `[0, 3]` |
| `target` | `"dst"` |
| `targetRange` | `[3, 0]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.6 節 · [実装](../../../src/expression_pitfalls.cpp) · [回帰試験](../../../tests/test_expression_pitfalls.py)

---

[← KL-RTL-030](KL-RTL-030.md) · [索引](README.md) · [KL-RTL-032 →](KL-RTL-032.md)
