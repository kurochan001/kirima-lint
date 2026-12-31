# KL-UVM-024　FIFO 仲裁で効かないシーケンス優先度

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

同じシーケンサに優先度 100 と 200 の要求を出しても、通常の FIFO 仲裁は到着順で選びます。待機中の両方から優先度で選ぶには仲裁方法も合わせる必要があります。

![FIFO → 100 と 200 → 到着順で選択 → 先着が優先。STRICT_FIFO → 100 と 200 → 優先度で選択 → 200 が優先。両方の要求が待機している場合です。実行中の転送は中断しません。](figures/KL-UVM-024.svg)

## 検出例

この例の `uvm_pkg` は、静的解析で呼び出しを識別するための最小宣言です。[実ライブラリでの確認方法](../../EVALUATION.ja.md#verification)も掲載しています。

`demo.sv`

```systemverilog
package uvm_pkg;
  typedef enum {UVM_SEQ_ARB_FIFO, UVM_SEQ_ARB_STRICT_FIFO} mode_t;
  class uvm_sequencer_base;
    function void set_arbitration(mode_t mode); endfunction
  endclass
  class uvm_sequence_base;
    task start(uvm_sequencer_base seqr, uvm_sequence_base parent = null,
               int priority_value = -1); endtask
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_sequence_base a = new(), b = new();
    automatic uvm_sequencer_base sqr = new();
    sqr.set_arbitration(UVM_SEQ_ARB_FIFO);
    fork
      a.start(sqr, null, 100);
      b.start(sqr, null, 200);
    join
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-024 --lang ja demo.sv
```

**19 行 26 列** に `KL-UVM-024` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 優先度を反映する | 厳密な優先度で選び、同順位では先着順にする設定を使います。 |
| 到着順を優先する | 指定した優先度を別の目的で使う場合は、その用途を明記します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -13,7 +13,7 @@
   initial begin
     automatic uvm_sequence_base a = new(), b = new();
     automatic uvm_sequencer_base sqr = new();
-    sqr.set_arbitration(UVM_SEQ_ARB_FIFO);
+    sqr.set_arbitration(UVM_SEQ_ARB_STRICT_FIFO);
     fork
       a.start(sqr, null, 100);
       b.start(sqr, null, 200);
```

## 検出範囲と根拠

同じシーケンサに対して別のシーケンスが `fork` 内で異なる定数優先度を指定する場合を調べます。直前の明示的 FIFO 設定か、既定動作を確認できる生成が必要です。動的な設定は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `firstPriority` | `100` |
| `mode` | `"UVM_SEQ_ARB_FIFO"` |
| `otherPriority` | `200` |
| `sequencer` | `"sqr"` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_uvm.cpp) · [回帰試験](../../../tests/test_verify_uvm.py)

---

[← KL-UVM-023](KL-UVM-023.md) · [索引](README.md) · [KL-SVA-001 →](KL-SVA-001.md)
