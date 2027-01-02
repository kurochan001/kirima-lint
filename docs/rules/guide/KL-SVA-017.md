# KL-SVA-017　リセットと逆の極性で検査を無効化

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

レジスタは `rst_n` が 0 のときリセットされるのに、アサーションは `rst_n` が 1 のとき無効になります。通常動作の間は判定されず、違反があっても報告されません。

![極性が逆 → rst_n = 1 → 通常動作 → 検査は無効。極性が一致 → rst_n = 1 → 通常動作 → 検査は有効。disable iff には検査を止める条件を書きます](figures/KL-SVA-017.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, req, output logic ack);
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) ack <= 1'b0;
    else        ack <= req;
  answered: assert property (
    @(posedge clk) disable iff (rst_n) req |=> ack);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-017 --lang ja demo.sv
```

**6 行 33 列** に `KL-SVA-017` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 通常動作を検査する | `disable iff (!rst_n)` とします。今まで無効だった検査が動き出すため、新しい違反が出ることがあります。 |
| リセット中だけを検査する | 意図どおりです。`disable iff` を使わず、前件に `!rst_n` を書くと目的が伝わりやすくなります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,5 +3,5 @@
     if (!rst_n) ack <= 1'b0;
     else        ack <= req;
   answered: assert property (
-    @(posedge clk) disable iff (rst_n) req |=> ack);
+    @(posedge clk) disable iff (!rst_n) req |=> ack);
 endmodule
```

## 検出範囲と根拠

同じモジュールの `always_ff` が非同期リセットとして使う信号と、モジュール直下の `assert`・`assume`・`cover` の `disable iff` を比べます。名前付きプロパティと `default disable iff` も対象です。条件は信号、その否定、どちらかを定数と比べる式、それらを `||` でつないだ式に限ります。マクロでよく使う `(rst_n) !== '0` も対象です。符号付きの 1 ビットは、符号付きの比較で 0 か −1 に広がるものとして計算します。信号の値で結果が変わらない比較、X や別の信号との比較は判定しません。同期リセット、両方の極性で使われる信号、階層をまたぐ接続は判定しません。`disabledWhen` は検査が無効になる信号値です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `activeLow` | `true` |
| `disabledWhen` | `"1"` |
| `reset` | `"rst_n"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、11.8.2、16.12 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_reset.cpp) · [回帰試験](../../../tests/test_runtime_reset.py)

---

[← KL-SVA-016](KL-SVA-016.md) · [索引](README.md) · [KL-SVA-018 →](KL-SVA-018.md)
