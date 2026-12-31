# KL-RTL-046　アドレスの重なるビットを OR で合成

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

32 バイト単位で並ぶ要素の先頭を求める例です。`base` と `index` がともに 1 なら、どちらもシフト後の値は 32 です。ビット OR の結果は 32、加算結果は 64 です。

![ビット OR → 32 と 32 → 同じ桁が 1 → 結果 32。加算 → 32 と 32 → 上の桁へ繰り上がる → 結果 64。ベースを大きな境界にそろえたテストだけでは差が出ないことがあります。](figures/KL-RTL-046.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [10:0] base, input logic [3:0] index, output logic [15:0] addr);
  assign addr = {base, 5'd0} | {7'd0, index, 5'd0};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-046 --lang ja demo.sv
```

**2 行 30 列** に `KL-RTL-046` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| ベースからの相対位置を求める | 対照例のように加算します。アドレス空間の上限も別途確認します。 |
| 互いに重ならないビットを合成する | ベース側の該当ビットを常に 0 にする制約を確認し、必要ならアサーションで保証します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [10:0] base, input logic [3:0] index, output logic [15:0] addr);
-  assign addr = {base, 5'd0} | {7'd0, index, 5'd0};
+  assign addr = {base, 5'd0} + {7'd0, index, 5'd0};
 endmodule
```

## 検出範囲と根拠

下位のゼロ埋めが同じ 2 つの連結で、片方の狭いフィールドだけ上位もゼロ埋めしてビット OR を取る形です。重なるビットが実際に同時に 1 になるかは入力条件によります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `base` | `"base"` |
| `offset` | `"index"` |
| `overlapLsb` | `5` |
| `overlapMsb` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_address.cpp) · [回帰試験](../../../tests/test_template_address.py)

---

[← KL-RTL-045](KL-RTL-045.md) · [索引](README.md) · [KL-RTL-047 →](KL-RTL-047.md)
