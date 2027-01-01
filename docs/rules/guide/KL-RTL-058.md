# KL-RTL-058　一巡する通し番号で決める順序

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`rtl` · `--check` · **助言**

到着順を通し番号で記録し、小さい番号を古いとみなす設計です。番号が最大値から 0 に戻ると、新しい項目の番号の方が小さくなります。短いテストでは番号が一巡しないため、長時間動かして初めて順序が入れ替わります。

![大小で比較 の場合は 13 が先 → 14 が先 → 0 が先　逆転。差の符号で比較 の場合は 13 が先 → 14 が先 → 15 が先。4 ビットの番号です。どの組も左側が先に到着しています。](figures/KL-RTL-058.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, push, slot, output wire slot1_older);
  logic [3:0] number;
  logic [3:0] order[2];
  always_ff @(posedge clk)
    if (!rst_n) number <= 4'd0;
    else if (push) begin
      order[slot] <= number;
      number <= number + 4'd1;
    end
  assign slot1_older = order[1] < order[0];
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-058 --lang ja demo.sv
```

**10 行 24 列** に `KL-RTL-058` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同時に残る番号の差を幅の半分未満に保てる | 差を符号付きで判定します。古い項目が長く残り得る場合、この方法では逆転を防げません。 |
| 項目が残る時間に上限がない | 使用中の項目内での順位を持ち、1 件終えるたびに後ろの順位を詰めます。 |
| 空になるたびに番号を 0 に戻す | 一巡する前に必ず空になることを、別の検査で保証します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,11 +1,11 @@
 module demo(input logic clk, rst_n, push, slot, output wire slot1_older);
   logic [3:0] number;
   logic [3:0] order[2];
   always_ff @(posedge clk)
     if (!rst_n) number <= 4'd0;
     else if (push) begin
       order[slot] <= number;
       number <= number + 4'd1;
     end
-  assign slot1_older = order[1] < order[0];
+  assign slot1_older = $signed(order[1] - order[0]) < 4'sd0;
 endmodule
```

## 検出範囲と根拠

リセット以外では増えるだけの番号を配列に保存し、同じ配列の 2 要素を `<`、`<=`、`>`、`>=` で比べる箇所を調べます。配列へ計算結果を書き戻す順位方式、空のときに番号を 0 に戻す設計、64 ビット以上の番号は対象外です。一巡するまで動かすかどうかは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `"order"` |
| `counter` | `"number"` |
| `operator` | `"<"` |
| `width` | `4` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.4、11.6.1、11.8.1 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_order.cpp) · [回帰試験](../../../tests/test_handbook_rtl.py)

---

[← KL-RTL-057](KL-RTL-057.md) · [索引](README.md) · [KL-RTL-059 →](KL-RTL-059.md)
