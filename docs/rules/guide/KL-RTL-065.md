# KL-RTL-065　二つの always @* が共有するループ変数

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`rtl` · `--check` · **助言**

`always @*` は、本体で読むループ変数の変化でも始まります。二つの処理が同じ `i` を使うと、一方のループが `i` を変えるたびに、もう一方が再び始まることがあります。互いに起こし合って時刻が進まなくなるか、正しく終わるかは、シミュレータの実行順で変わります。

![変数を共有 → 一方が i を変更 → 他方が始まる → 起こし合う。ループ内で宣言 → 処理ごとの i → 互いに無関係 → 一度で終わる。ループ変数は、for 文の中で宣言すると処理ごとに分かれます](figures/KL-RTL-065.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [3:0] a, b, output logic [3:0] y, z);
  integer i;
  always @* for (i = 0; i < 4; i = i + 1) y[i] = a[i];
  always @* for (i = 0; i < 4; i = i + 1) z[i] = ~b[i];
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-065 --lang ja demo.sv
```

**4 行 18 列** に `KL-RTL-065` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 処理ごとに独立して数える | `for (int i = 0; …)` のように、ループの中で宣言します。 |
| Verilog-2005 の範囲で書く | 処理を名前付きブロックにして、その中で `integer i;` を宣言します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,4 @@
 module demo(input logic [3:0] a, b, output logic [3:0] y, z);
-  integer i;
-  always @* for (i = 0; i < 4; i = i + 1) y[i] = a[i];
-  always @* for (i = 0; i < 4; i = i + 1) z[i] = ~b[i];
+  always @* for (int i = 0; i < 4; i = i + 1) y[i] = a[i];
+  always @* for (int i = 0; i < 4; i = i + 1) z[i] = ~b[i];
 endmodule
```

## 検出範囲と根拠

モジュールで宣言した変数を、二つ以上の `always @*` が `for` のループ変数として使う場合を調べます。ループ内や名前付きブロック内の変数、一つの処理だけで使う変数、クロックで始まる処理との共有は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `processes` | `2` |
| `variable` | `"i"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2.1、9.4.2.2 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rtl.cpp) · [回帰試験](../../../tests/test_issues_rtl.py)

---

[← KL-RTL-064](KL-RTL-064.md) · [索引](README.md) · [KL-RTL-066 →](KL-RTL-066.md)
