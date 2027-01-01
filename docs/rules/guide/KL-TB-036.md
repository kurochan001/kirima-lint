# KL-TB-036　整数の除算で失うクロック周期の端数

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`PERIOD / 2` は整数同士の除算なので、小数部が切り捨てられます。`PERIOD = 5` の半周期は 2.5 ns ではなく 2 ns になり、周期は 4 ns に縮みます。

![整数の除算 → 5 / 2 → 遅延は 2 ns → 周期は 4 ns。実数の除算 → 5 / 2.0 → 遅延は 2.5 ns → 周期は 5 ns。時間精度も 100 ps なので、2.5 ns をそのまま表せます](figures/KL-TB-036.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ns; timeprecision 100ps;
  parameter int PERIOD = 5;
  bit clk;
  always #(PERIOD / 2) clk = ~clk;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-036 --lang ja demo.sv
```

**5 行 12 列** に `KL-TB-036` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 指定した周期を守る | 除数を `2.0` にするか、`PERIOD` を `realtime` で宣言します。端数を表せる時間精度も必要です。 |
| 整数の遅延だけを使う | 偶数の周期に変えます。割り切れる値なら指摘されません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,5 +2,5 @@
   timeunit 1ns; timeprecision 100ps;
   parameter int PERIOD = 5;
   bit clk;
-  always #(PERIOD / 2) clk = ~clk;
+  always #(PERIOD / 2.0) clk = ~clk;
 endmodule
```

## 検出範囲と根拠

遅延の式に整数の `/` があり、展開後の値で余りが 0 にならない場合だけを調べます。インスタンスごとのパラメータ値を使います。実行時に変わる変数の除算、実数を含む除算、割り切れる値は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `dividend` | `5` |
| `divisor` | `2` |
| `quotient` | `2` |
| `remainder` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.1、11.4.3 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_time.cpp) · [回帰試験](../../../tests/test_semantics_time.py)

---

[← KL-TB-035](KL-TB-035.md) · [索引](README.md) · [KL-TB-037 →](KL-TB-037.md)
