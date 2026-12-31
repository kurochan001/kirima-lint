# KL-RTL-041　イベントに優先する書き込みクリア

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

1 を書いて消すフラグ（W1C）では、イベントと書き込みが同じクロックで起きた場合の優先順位が重要です。例では先頭の `if` が成立すると、後続のイベントでフラグを立てる機会がなくなります。

![クリア優先 → 書き込みとイベント → 先にクリアが成立 → フラグは 0。セット優先 → 書き込みとイベント → 先にセットが成立 → フラグは 1。どちらを残すかはレジスタ仕様で決めます。別々のサイクルでの試験だけでは差が出ません。](figures/KL-RTL-041.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, wr, sel, event_i, input logic [7:0] data, output logic flag);
  always_ff @(posedge clk) begin
    if (wr && sel && data[0]) flag <= 1'b0;
    else if (event_i) flag <= 1'b1;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-041 --lang ja demo.sv
```

**3 行 9 列** に `KL-RTL-041` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 新着イベントを残す | 対照例のようにセットを先に判定し、同時発生後の割り込みと読み戻しを確認します。 |
| クリアを優先する | 順序を維持します。同じサイクルのイベントを捨ててよい仕様か確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, wr, sel, event_i, input logic [7:0] data, output logic flag);
   always_ff @(posedge clk) begin
-    if (wr && sel && data[0]) flag <= 1'b0;
-    else if (event_i) flag <= 1'b1;
+    if (event_i) flag <= 1'b1;
+    else if (wr && sel && data[0]) flag <= 1'b0;
   end
 endmodule
```

## 検出範囲と根拠

単一エッジの `always_ff` で、許可信号とデータの固定ビットの論理積によるクリアの後に、別の 1 ビット信号によるセットが続く形です。両方が同時に成立するか、実際に W1C かは判断しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bitIndex` | `0` |
| `dataSignal` | `"data"` |
| `flag` | `"flag"` |
| `priority` | `"clear"` |
| `setSignal` | `"event_i"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_reset.cpp) · [回帰試験](../../../tests/test_ddr_reset.py)

---

[← KL-RTL-040](KL-RTL-040.md) · [索引](README.md) · [KL-RTL-042 →](KL-RTL-042.md)
