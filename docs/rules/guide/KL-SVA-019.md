# KL-SVA-019　Verilator が誤判定するシーケンス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`tb` · `--check` · **助言**

Verilator 5.052 と 5.054 は、一部のシーケンスをエラーなしで受理し、規格と異なる結果を報告しました。違反を見逃す形と、正しい波形を不合格にする形があります。

![!ack[*0:6] の後に続く の場合は 不合格　誤報 → 不合格 → 不合格。補助レジスタ の場合は 合格 → 不合格 → 不合格。この例を 5.052 と 5.054 で実行した結果です。規格上、左端は合格です。](figures/KL-SVA-019.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, req, ack, ok);
  check: assert property (@(posedge clk) disable iff (!rst_n)
    req |=> !ack[*0:6] ##1 (ack && ok));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-019 --lang ja demo.sv
```

**3 行 13 列** に `KL-SVA-019` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Verilator で実行する | 補助レジスタで状態を持ち、固定の遅延で判定します。合格する波形と違反する波形の両方で確かめます。 |
| 別のツールだけで使う | この規則を選びません。Verilator の版を更新したら、同じ波形で結果を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,4 +1,14 @@
 module demo(input logic clk, rst_n, req, ack, ok);
+  logic waiting;
+  logic [2:0] elapsed;
+  always_ff @(posedge clk)
+    if (!rst_n || req) begin
+      waiting <= rst_n;
+      elapsed <= 3'd0;
+    end else if (waiting) begin
+      waiting <= !ack && elapsed != 3'd6;
+      elapsed <= elapsed + 3'd1;
+    end
   check: assert property (@(posedge clk) disable iff (!rst_n)
-    req |=> !ack[*0:6] ##1 (ack && ok));
+    waiting && (ack || elapsed == 3'd6) |-> ack && ok);
 endmodule
```

## 検出範囲と根拠

`assert property` の含意だけを、実測した形に限って調べます。版は自動判別しません。

| `form` | 対象の形 | 観測した結果 | 版 |
|---|---|---|---|
| `consequentRepetition` | 結果側の範囲付き繰り返し `[*m:n]`、`[*m:$]` の後に別の項が続く | 上限ありは正しい波形も不合格、上限なしは違反を見逃す | 5.052、5.054 |
| `consequentGoto` | 結果側の `[->n]` の後に別の項が続く | 違反を見逃す | 5.052、5.054 |
| `throughoutGoto` | 結果側の `throughout` の右辺が `[->n]` | 最初のサイクルで完了すると、後の正しい波形を不合格にする | 5.052、5.054 |
| `capturedValue` | 条件側でローカル変数に取り込み、2 サイクル以上後に使う | 取り込んだ値が保たれず、正しい波形を不合格にする | 5.052、5.054 |
| `antecedentDelayRange` | 条件側の `##[m:n]` | 違反を見逃す | 5.052 |
| `consequentDelayRange` | 結果側の `##[m:n]` の後に別の項が続く | 違反を見逃す。5.054 は未対応のエラーで止まる | 5.052 |

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"consequentRepetition"` |
| `verilator` | `"5.052, 5.054"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9、16.10、16.12.7 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_tools.cpp) · [回帰試験](../../../tests/test_handbook_tb.py)

---

[← KL-SVA-018](KL-SVA-018.md) · [索引](README.md) · [KL-SVA-020 →](KL-SVA-020.md)
