# KL-TB-032　パラメーターに追従しない期待値の幅

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`tb` · `--check` · **助言**

期待値をまとめるベクタの幅が数値で固定され、添字だけがパラメーターで増えます。既定の構成ではちょうど収まるため、問題は見えません。行数を増やすと、収まらない期待値は保存されません。

![32 ビット固定 の場合は 3 行を保存 → 4 行を保存 → 5 行目は X。8*ROWS ビット の場合は 3 行を保存 → 4 行を保存 → 5 行を保存。Icarus Verilog の結果です。Verilator 5.054 では 5 行目が 1 行目を上書きしました。](figures/KL-TB-032.svg)

## 検出例

`demo.sv`

```systemverilog
module demo #(parameter int ROWS = 4)
            (input logic clk, input logic [7:0] data[ROWS]);
  logic [31:0] expected;
  always @(posedge clk)
    for (int r = 0; r < ROWS; r++) expected[8*r +: 8] <= data[r];
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-032 --lang ja demo.sv
```

**5 行 36 列** に `KL-TB-032` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 複数の構成で使う | 幅を添字と同じパラメーターから計算します。 |
| 対応する構成を限定する | 上限を超えた構成を `$fatal` か `$error` で止めます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo #(parameter int ROWS = 4)
             (input logic clk, input logic [7:0] data[ROWS]);
-  logic [31:0] expected;
+  logic [8*ROWS-1:0] expected;
   always @(posedge clk)
     for (int r = 0; r < ROWS; r++) expected[8*r +: 8] <= data[r];
 endmodule
```

## 検出範囲と根拠

数値だけで幅を書いたベクタを、上書きできるパラメーターと共に増える添字で選ぶ箇所を調べます。現在の構成で最上位ビットにちょうど届くか、超える場合だけ指摘します。余りのあるベクタ、パラメーターの値を検査して止める記述がある場合、加算と乗算以外を含む添字は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `highestBit` | `31` |
| `parameters` | `["ROWS"]` |
| `vector` | `"expected"` |
| `width` | `32` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.5.1 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_tb.cpp) · [回帰試験](../../../tests/test_handbook_tb.py)

---

[← KL-TB-031](KL-TB-031.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
