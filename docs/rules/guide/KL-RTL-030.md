# KL-RTL-030　添字が狭くて選べないビット

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **助言**

2 ビットの符号なし添字で表現できる既知の値は 0〜3 です。`flags` は 8 ビットあるので、`flags[4]` から `flags[7]` はこの参照から選べません。範囲外を読んでいなくても、必要な範囲に届かない場合があります。

![i の最大値は 3。上位 4 ビットを選ぶ番号は表現できない。](figures/KL-RTL-030.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] flags, input logic [1:0] i, output logic q);
  assign q = flags[i];
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-030 demo.sv
```

**2 行 20 列** に `KL-RTL-030` が 1 件（`advice`、終了値 `0`）。関連位置はベクタの宣言（1 行 31 列）、添字の宣言（1 行 56 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 全 8 ビットを選ぶ | 対照例は 3 ビットに広げます。上位階層の入力幅と値の生成元にも新しいビットが必要です。 |
| 下位 4 ビット専用 | 4 ビット分の部分ベクタを名前付きで定義し、そこから選びます。長さが 2 のべき乗でない場合は大きすぎる番号も別に検査します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,2 +1,2 @@
-module demo(input logic [7:0] flags, input logic [1:0] i, output logic q);
+module demo(input logic [7:0] flags, input logic [2:0] i, output logic q);
   assign q = flags[i];
```

**確認方法**　最大で選べる番号 3、その次の 4、最後の 7 に 1 を置き、番号を生成する側から値を追います。

## 検出範囲と根拠

- **検出条件**　最小添字が 0 の packed ベクタと単純な符号なし添字で、表せる最大値 `maxIndex` が最大添字を下回る場合。
- **対象外・限界**　定数、符号付き添字、計算式、十分な幅。上位ビットが他の箇所で参照されているか、使用禁止かは判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 添字 | `index` | `i` |
| 添字の幅 | `indexWidth` | `2` |
| 選べる最大番号 | `maxIndex` | `3` |
| 選択元のベクタ | `vector` | `flags` |
| 信号幅 | `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.5.1、11.6 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-008　packed ベクタの添字方向の違い](KL-RTL-008.md) · [KL-RTL-011　比較定数の暗黙の幅拡張](KL-RTL-011.md)

---

[← KL-RTL-029](KL-RTL-029.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
