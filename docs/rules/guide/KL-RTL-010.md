# KL-RTL-010　ストリーミング連結の幅未指定整数

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

`{>>{x, 1}}` の十進リテラル `1` はこの例で 32 ビットです。`x` が 1 ビットなので全体は 33 ビットになり、`x` は `q[32]` に置かれます。値の大きさから最小幅が選ばれるわけではありません。

![連結の中で占める幅が変わると、その左にある x の位置も変わる。幅を省略 → x は 1 ビット → 1 は 32 ビット → 33 ビット中の bit 32。幅を明示 → x は 1 ビット → 1'b1 は 1 ビット → 2 ビット中の bit 1。](figures/KL-RTL-010.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic x, output logic [32:0] q);
  assign q = {>>{x, 1}};
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-010 demo.sv
```

**2 行 21 列** に `KL-RTL-010` が 1 件（`advice`、終了値 `0`）。関連位置はストリーミング連結（2 行 14 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 32 ビットのワードを送る | 対照例の `32'd1` で幅を固定します。総幅とフィールド位置はこの例のままです。 |
| フラグ 1 ビットを付加する | `1'b1` とし、受け側も 2 ビットにそろえます。並べ替え方向とスライス幅も仕様の一部です。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic x, output logic [32:0] q);
-  assign q = {>>{x, 1}};
+  assign q = {>>{x, 32'd1}};
 endmodule
```

**確認方法**　`x=1` のときに先頭の 1 が何番のビットに届くか、受信側の切り出し位置から逆算します。

## 検出範囲と根拠

- **検出条件**　ストリーミング連結に直接置いた幅未指定の整数。`literalWidth` は解析時に決まったビット数です。
- **対象外・限界**　幅指定済みの整数や `'0`。通常の連結での幅未指定は `unsized-concat` を確認します。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 整数の幅 | `literalWidth` | `32` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.7、11.4、11.6 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-009　packed 構造体と連結の境界ずれ](KL-RTL-009.md) · [KL-RTL-011　比較定数の暗黙の幅拡張](KL-RTL-011.md)

---

[← KL-RTL-009](KL-RTL-009.md) · [索引](README.md) · [KL-RTL-011 →](KL-RTL-011.md)
