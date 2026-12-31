# KL-RTL-040　連結の中央で隣接 2 ビットが逆順

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

`addr[21:20]` が `2'b10` のとき、例の連結ではこの部分が `2'b01` になります。読み書きが同じ変換を使うと、データの読み戻しだけでは取り違えに気付けない場合があります。

![中央を交換 → 21 と 20 が 10 → 20、21 の順に連結 → 結果は 01。降順のまま → 21 と 20 が 10 → 21、20 の順に連結 → 結果は 10。2 ビットが両方 0 または両方 1 なら、交換の有無が結果に現れません。](figures/KL-RTL-040.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [29:4] addr, output logic [15:0] row);
  assign row = {addr[29:22], addr[20], addr[21], addr[19:14]};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-040 --lang ja demo.sv
```

**2 行 30 列** に `KL-RTL-040` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 素直な連続アドレス | 対照例のように 1 つの範囲で選びます。行、バンク、列を外部から観測して照合します。 |
| 意図的な並べ替え | アドレス変換表と照合し、交換する 2 ビットの値が異なる場合をテストします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [29:4] addr, output logic [15:0] row);
-  assign row = {addr[29:22], addr[20], addr[21], addr[19:14]};
+  assign row = addr[29:14];
 endmodule
```

## 検出範囲と根拠

同じ符号なしの降順バスから選ぶ 4 要素の連結で、上下の定数範囲の間に挟まれた 2 ビットだけが逆順の形を調べます。任意の並べ替えや配線を追う検査は行いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `firstIndex` | `20` |
| `lsb` | `14` |
| `msb` | `29` |
| `secondIndex` | `21` |
| `signal` | `"addr"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.12 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_slices.cpp) · [回帰試験](../../../tests/test_ddr_slices.py)

---

[← KL-RTL-039](KL-RTL-039.md) · [索引](README.md) · [KL-RTL-041 →](KL-RTL-041.md)
