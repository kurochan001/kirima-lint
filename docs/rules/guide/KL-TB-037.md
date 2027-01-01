# KL-TB-037　時間精度より細かい遅延の丸め

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

遅延は、そのモジュールの時間精度に合わせて丸められます。精度が 1 ns なら `#2.5` は 3 ns になり、クロックの周期は 5 ns ではなく 6 ns です。

![精度 1 ns → #2.5 → 遅延は 3 ns → 周期は 6 ns。精度 100 ps → #2.5 → 遅延は 2.5 ns → 周期は 5 ns。ほかのモジュールがより細かい精度を使っていても、丸めの単位は変わりません](figures/KL-TB-037.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ns; timeprecision 1ns;
  bit clk;
  always #2.5 clk = ~clk;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-037 --lang ja demo.sv
```

**4 行 11 列** に `KL-TB-037` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 書いた遅延を守る | 時間精度を細かくします。`` `timescale `` と `timeprecision` のどちらが有効かも確認します。 |
| 現在の精度を保つ | 遅延を精度の整数倍に書き直します。実際の周期がコードから読み取れます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo;
-  timeunit 1ns; timeprecision 1ns;
+  timeunit 1ns; timeprecision 100ps;
   bit clk;
   always #2.5 clk = ~clk;
 endmodule
```

## 検出範囲と根拠

遅延に書いた数値と時間リテラルは、精度で表せなければ指摘します。パラメータなど他の定数は、丸めによる差が 1% 以上の場合に限ります。時間単位と精度の指定がないモジュールと、実行時に決まる遅延は除きます。`requested` と `applied` は `unit` を単位とする値です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `applied` | `3.0` |
| `precision` | `"1ns"` |
| `requested` | `2.5` |
| `unit` | `"1ns"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 3.14.1 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_time.cpp) · [回帰試験](../../../tests/test_semantics_time.py)

---

[← KL-TB-036](KL-TB-036.md) · [索引](README.md) · [KL-TB-038 →](KL-TB-038.md)
