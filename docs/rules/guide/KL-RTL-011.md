# KL-RTL-011　比較定数の暗黙の幅拡張

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

`n < 7'd4` は 8 ビットの `n` と比較するため、右辺の 7 ビットが 8 ビットに拡張されます。この値では境界は 4 のままです。問題になりやすいのは、定数が先に狭い幅で切り詰められる変更です。

![上位に 0 を補う。変換の前後で数値は 4 のまま。](figures/KL-RTL-011.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] n, output logic q);
  assign q = n < 7'd4;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-011 demo.sv
```

**2 行 18 列** に `KL-RTL-011` が 1 件（`advice`、終了値 `0`）。関連位置はもう一方のオペランド（2 行 14 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 比較値がデータ幅に従う | 対照例では `8'd4` とします。幅をパラメータ化するなら、同じ型の定数に名前を付けると追従しやすくなります。 |
| 狭い形式で供給される定数 | 元の範囲で表現できるかを先に確認します。7 ビットでは 128 を保持できず、後から 8 ビットに広げても失った桁は戻りません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [7:0] n, output logic q);
-  assign q = n < 7'd4;
+  assign q = n < 8'd4;
 endmodule
```

**確認方法**　境界直前の 3、境界の 4、上位ビットだけが立つ 128 を比較し、符号と不等号も一緒に点検します。

## 検出範囲と根拠

- **検出条件**　等値、不等値、大小比較で幅指定済みの符号なし定数が暗黙に広がる形。`side` は定数側、`fromWidth` と `toWidth` は変換前後です。
- **対象外・限界**　符号付き、X/Z を含む定数、幅未指定、明示変換。拡張があるだけで誤比較と判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 拡張前の幅 | `fromWidth` | `7` |
| 演算子 | `operator` | `<` |
| 定数の位置 | `side` | `right` |
| 拡張後の幅 | `toWidth` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.7、11.6、11.8 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-001　部分選択で符号を失った算術右シフト](KL-RTL-001.md) · [KL-RTL-010　ストリーミング連結の幅未指定整数](KL-RTL-010.md)

---

[← KL-RTL-010](KL-RTL-010.md) · [索引](README.md) · [KL-RTL-012 →](KL-RTL-012.md)
