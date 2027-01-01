# KL-RTL-061　時刻 0 に実行されない組み合わせ処理

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`rtl` · `--check` · **助言**

`always @*` は、入力が変化するまで待ちます。入力がすべて宣言時の初期値で決まっていると、時刻 0 に変化が起きません。出力は最初の変化まで X のままです。

![always @* の場合は xxxx → xxxx → 0001。always_comb の場合は 0000 → 0000 → 0001。count は宣言で 0、最初のクロックで 1 になります。Icarus Verilog で実行した値です。](figures/KL-RTL-061.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, output logic [3:0] gray);
  logic [3:0] count = 4'd0;
  always_ff @(posedge clk) count <= count + 4'd1;
  always @* gray = count ^ (count >> 1);
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-061 --lang ja demo.sv
```

**4 行 10 列** に `KL-RTL-061` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 組み合わせ回路を書く | `always_comb` に変えます。時刻 0 に必ず 1 回実行されます。 |
| Verilog-2005 の記法を保つ | 連続代入で書くか、リセットで入力の値を変化させます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo(input logic clk, output logic [3:0] gray);
   logic [3:0] count = 4'd0;
   always_ff @(posedge clk) count <= count + 4'd1;
-  always @* gray = count ^ (count >> 1);
+  always_comb gray = count ^ (count >> 1);
 endmodule
```

## 検出範囲と根拠

読む信号がすべて同じモジュール内で既知の初期値を持ち、4 値の出力に初期値がない `always @*` を調べます。`initial` で変更する信号や、ポートから受け取る信号を 1 つでも読む場合は対象外です。入力が上位階層の初期値だけで決まる場合も同じ現象が起きますが、この検査では分かりません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `inputs` | `["count"]` |
| `output` | `"gray"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.8、9.2.2.2.2 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_process.cpp) · [回帰試験](../../../tests/test_handbook_rtl.py)

---

[← KL-RTL-060](KL-RTL-060.md) · [索引](README.md) · [KL-RTL-062 →](KL-RTL-062.md)
