# KL-RTL-053　中間信号で失う桁上がり

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`rtl` · `--check` · **助言**

8 ビットの `a` と `b` をいったん 8 ビットの `low` に保存すると、桁上がりは消えます。後で 9 ビットに広げても、失った値は戻りません。

![切り詰め → f0 + 20 → low = 10 → sum = 010。直接代入 → f0 + 20 → 9 ビットで加算 → sum = 110。16 進表記。最初の代入先の幅が加算結果を左右します。](figures/KL-RTL-053.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [7:0] a, b, output logic [8:0] sum);
  logic [7:0] low;
  always_ff @(posedge clk) low <= a + b;
  assign sum = 9'(low);
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-053 --lang ja demo.sv
```

**4 行 16 列** に `KL-RTL-053` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 桁上がりが必要 | 同じクロックで最終幅の出力に直接代入します。中間値を共有するなら中間信号自体を広げます。 |
| 折り返しが必要 | 切り捨てる位置を設計仕様に記載し、境界の前後を試験します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,5 +1,3 @@
 module demo(input logic clk, input logic [7:0] a, b, output logic [8:0] sum);
-  logic [7:0] low;
-  always_ff @(posedge clk) low <= a + b;
-  assign sum = 9'(low);
+  always_ff @(posedge clk) sum <= a + b;
 endmodule
```

## 検出範囲と根拠

符号なしの 2 信号の加算を中間信号に保存し、その後に広げる形を追います。自己加算、複数の書き込みや部分選択は除きます。暗黙の拡張で既存の幅警告と統合した場合は警告のままです。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `fromWidth` | `8` |
| `intermediate` | `"low"` |
| `requiredWidth` | `9` |
| `target` | `"sum"` |
| `toWidth` | `9` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.6.1、11.8.2 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_arith.cpp) · [回帰試験](../../../tests/test_verify_arith.py)

---

[← KL-RTL-052](KL-RTL-052.md) · [索引](README.md) · [KL-RTL-054 →](KL-RTL-054.md)
