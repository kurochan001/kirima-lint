# KL-RTL-066　後の代入より先に読む組み合わせ回路の変数

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`rtl` · `--check` · **助言**

組み合わせ回路のブロックは、自分が代入する変数の変化では再実行されません。同じブロックで後から代入する変数を先に読むと、前回の実行で残った値が出力に出ます。

![読んでから代入 → a を 0 → 3 → sum は前回の 1 → y = 1。代入してから読む → a を 0 → 3 → sum = 4 → y = 4。左から順に、入力の変化、y を決める時点の sum、出力です](figures/KL-RTL-066.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] a, output logic [7:0] y);
  logic [7:0] sum;
  always_comb begin
    y = sum;
    sum = a + 8'd1;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-066 --lang ja demo.sv
```

**4 行 9 列** に `KL-RTL-066` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 今回の入力から出力を決める | 中間の変数への代入を、読む文より前に移します。 |
| 前回の値を保持する | `always_ff` のレジスタに分け、クロックで更新します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo(input logic [7:0] a, output logic [7:0] y);
   logic [7:0] sum;
   always_comb begin
+    sum = a + 8'd1;
     y = sum;
-    sum = a + 8'd1;
   end
 endmodule
```

## 検出範囲と根拠

`always_comb`、`always_latch`、`always @*` の中で、モジュールの変数を読み、同じ部分への代入がその経路では後にしかない場合を調べます。`if` と `case` は分岐ごとに順序を追い、構造体のメンバーと固定の範囲は別々に扱います。

代入先自身を右辺で読む形は [`KL-RTL-005`](KL-RTL-005.md) の対象なので除きます。添字が変数の要素、ノンブロッキング代入の対象、呼び出した関数やタスクが代入する変数、遅延や待機を含むブロックも除きます。

この誤りはツールによって見え方が違います。掲載例では、Icarus Verilog 13.0 が規格どおり古い値を、Verilator 5.054 が新しい値を出力しました。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `process` | `"always_comb"` |
| `variable` | `"sum"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2.1、9.4.2.2 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_rtl.cpp) · [回帰試験](../../../tests/test_suite_rtl.py)

---

[← KL-RTL-063](KL-RTL-063.md) · [索引](README.md) · [KL-RTL-067 →](KL-RTL-067.md)
