# KL-SVA-020　Yosys で回路から外れる階層参照

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`tb` · `--check` · **助言**

Yosys 0.70 は、インスタンス内の信号を `u_fifo.count` のように参照してもエラーにしません。同じ名前の新しい線を作り、警告だけを出します。検査はその線を見るため、回路の動作を証明したことになりません。

![階層名で参照 の場合は 警告のみ → 駆動元のない線 → 回路と無関係。ポートで引き出す の場合は 警告なし → FIFO の count → FIFO の動作。Yosys 0.70 で read_verilog -sv -formal を使った結果です。](figures/KL-SVA-020.svg)

## 検出例

`demo.sv`

```systemverilog
module fifo(input logic clk, rst_n, push, output wire full);
  logic [2:0] count;
  always_ff @(posedge clk)
    if (!rst_n) count <= 3'd0;
    else if (push && !full) count <= count + 3'd1;
  assign full = count == 3'd4;
endmodule

module demo(input logic clk, rst_n, push);
  wire full;
  fifo u_fifo(.clk, .rst_n, .push, .full);
  always @(posedge clk)
    if (rst_n) assert (u_fifo.count <= 3'd4);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-020 --lang ja demo.sv
```

**13 行 24 列** に `KL-SVA-020` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 設計にポートを追加できる | 検査する信号を出力ポートで引き出します。 |
| 設計を変更できない | 検査をモジュールの内側に `include` で差し込みます。読み込まれた検査の名前を一覧と照合します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,14 +1,15 @@
-module fifo(input logic clk, rst_n, push, output wire full);
-  logic [2:0] count;
+module fifo(input logic clk, rst_n, push, output wire full,
+            output logic [2:0] count);
   always_ff @(posedge clk)
     if (!rst_n) count <= 3'd0;
     else if (push && !full) count <= count + 3'd1;
   assign full = count == 3'd4;
 endmodule
 
 module demo(input logic clk, rst_n, push);
   wire full;
-  fifo u_fifo(.clk, .rst_n, .push, .full);
+  wire [2:0] count;
+  fifo u_fifo(.clk, .rst_n, .push, .full, .count);
   always @(posedge clk)
-    if (rst_n) assert (u_fifo.count <= 3'd4);
+    if (rst_n) assert (count <= 3'd4);
 endmodule
```

## 検出範囲と根拠

`initial` と `final` を除く手続きの中で、即時 `assert`、`assume`、`cover` の条件がインスタンス内の信号を階層名で読む箇所を調べます。同じモジュールの `generate` ブロック、インターフェース、上位階層への参照は対象外です。並行アサーションは Yosys 0.70 の構文解析で止まるため扱いません。別の読み込み方法を使う場合は、この規則を選びません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `kind` | `"assert"` |
| `path` | `"u_fifo.count"` |
| `yosys` | `"0.70"` |

[Yosys 0.70 の記録](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-register-formal/README.ja.md) · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_tools.cpp) · [回帰試験](../../../tests/test_handbook_tb.py)

---

[← KL-SVA-019](KL-SVA-019.md) · [索引](README.md) · [KL-SVA-021 →](KL-SVA-021.md)
