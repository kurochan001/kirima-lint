# KL-RTL-045　バイト数とレーンマスクの不一致

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

下位から有効なバイトを数える表で、3 バイトを指定したときに 4 バイトすべてが有効になります。先頭から 3 バイトだけを照合するテストでは、末尾の 1 バイトの上書きを見逃します。

![検出例 → 残り 3 バイト → マスク 1111 → 4 バイト有効。対照例 → 残り 3 バイト → マスク 0111 → 3 バイト有効。余り 0 をフル幅に対応させる表の例です。1 ビットが 1 バイトに対応します。](figures/KL-RTL-045.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [1:0] n, output logic [3:0] mask);
  always_comb case (n)
    2'd1: mask = 4'h1;
    2'd2: mask = 4'h3;
    2'd3: mask = 4'hf;
    default: mask = 4'hf;
  endcase
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-045 --lang ja demo.sv
```

**5 行 18 列** に `KL-RTL-045` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 指定したバイトだけ更新する | 対照例では上位 1 バイトを保持します。転送前後で対象外のバイトも照合します。 |
| 一部の長さを切り上げる | 例外の長さを仕様に残し、余分な書き込みが隣接データに影響しないか確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   always_comb case (n)
     2'd1: mask = 4'h1;
     2'd2: mask = 4'h3;
-    2'd3: mask = 4'hf;
+    2'd3: mask = 4'h7;
     default: mask = 4'hf;
   endcase
 endmodule
```

## 検出範囲と根拠

符号なしの 2〜6 ビットの選択値に対する通常の `case` で、非ゼロの全項目と全ビット 1 の `default` が必要です。同一の 4 値変数に対するブロッキング代入で、下位から指定数だけ 1 が並ぶ規則から外れる項目が 1 個だけの場合に報告します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `actualMask` | `15` |
| `expectedMask` | `7` |
| `itemValue` | `3` |
| `mask` | `"mask"` |
| `selector` | `"n"` |
| `width` | `4` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.5 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_mask.cpp) · [回帰試験](../../../tests/test_template_mask.py)

---

[← KL-RTL-044](KL-RTL-044.md) · [索引](README.md) · [KL-RTL-046 →](KL-RTL-046.md)
