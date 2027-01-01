# KL-RTL-059　書き込める要素の一部だけを調べるループ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`rtl` · `--check` · **助言**

配列の要素数より少ない回数で回るループが、使用中の要素を数えています。書き込みの添字はループの範囲外も指せるため、そこに記録された要求は集計に現れません。添字は配列の範囲内なので、範囲外アクセスの警告も出ません。

![i < 2 で集計 の場合は busy = 1 → busy = 1 → busy = 0　漏れ。i < 4 で集計 の場合は busy = 1 → busy = 1 → busy = 1。それぞれの tag の要求を 1 件だけ受け付けた直後の値です。](figures/KL-RTL-059.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, accept, input logic [1:0] tag,
            output logic busy);
  logic [3:0] waiting;
  always_ff @(posedge clk)
    if (!rst_n) waiting <= 4'd0;
    else if (accept) waiting[tag] <= 1'b1;
  always_comb begin
    busy = 1'b0;
    for (int i = 0; i < 2; i++) busy |= waiting[i];
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-059 --lang ja demo.sv
```

**9 行 21 列** に `KL-RTL-059` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべての要素を使う | ループの上限を配列の要素数に合わせます。`$size` や同じパラメーターを使うと変更時もずれません。 |
| 一部の要素だけを使う構成にする | 範囲外の添字を受け付けない条件を、受け付け側に加えます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,11 +1,11 @@
 module demo(input logic clk, rst_n, accept, input logic [1:0] tag,
             output logic busy);
   logic [3:0] waiting;
   always_ff @(posedge clk)
     if (!rst_n) waiting <= 4'd0;
     else if (accept) waiting[tag] <= 1'b1;
   always_comb begin
     busy = 1'b0;
-    for (int i = 0; i < 2; i++) busy |= waiting[i];
+    for (int i = 0; i < 4; i++) busy |= waiting[i];
   end
 endmodule
```

## 検出範囲と根拠

上限が定数の `for` で読み、同じ配列に変数の添字で書き込む場合を調べます。添字の変数を別の場所で比較している場合、配列全体や残りの要素を読む箇所がある場合、同じ配列へ値をずらす代入は対象外です。添字を受け取る前に別モジュールで制限している構成では、指摘が不要なことがあります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `"waiting"` |
| `entries` | `4` |
| `highestIndex` | `3` |
| `index` | `"tag"` |
| `lastInLoop` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.4、12.7.1 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_order.cpp) · [回帰試験](../../../tests/test_handbook_rtl.py)

---

[← KL-RTL-058](KL-RTL-058.md) · [索引](README.md) · [KL-RTL-060 →](KL-RTL-060.md)
