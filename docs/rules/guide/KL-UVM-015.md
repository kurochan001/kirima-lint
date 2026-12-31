# KL-UVM-015　応答キューの深さが 0

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`set_response_queue_depth(0)` では新しい応答を格納する空きがありません。既存の応答があると、Kirima UVM の修正モードは深さを件数未満に縮めたことも報告します。

![深さ 0 → 保管数 0 → 応答が到着 → 空きなし。深さ 8 → 保管数 0 → 応答が到着 → 1 件を格納。空の状態と容量がゼロの状態を区別します](figures/KL-UVM-015.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_sequence_base;
    function void set_response_queue_depth(int value); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class sample_seq extends uvm_sequence_base; endclass
  sample_seq seq;
  initial begin
    seq = new();
    seq.set_response_queue_depth(0);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-015 --lang ja demo.sv
```

**12 行 34 列** に `KL-UVM-015` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 一定数の応答を保管する | 同時に未処理となる最大数を見積もり、正の値を指定します。 |
| 上限を設けない | 無制限は `-1` です。応答を回収しないとメモリを消費し続けます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,6 +9,6 @@
   sample_seq seq;
   initial begin
     seq = new();
-    seq.set_response_queue_depth(0);
+    seq.set_response_queue_depth(8);
   end
 endmodule
```

## 検出範囲と根拠

定数 0 に設定した箇所を示します。現在の件数と正の深さの大小関係、応答ハンドラへの直接配送は追跡しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_sequence_base"` |
| `method` | `"set_response_queue_depth"` |
| `package` | `"uvm_pkg"` |
| `value` | `0` |

IEEE 1800.2-2020 14.2.7.7 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_reporting.cpp) · [回帰試験](../../../tests/test_kirima_reporting.py)

---

[← KL-UVM-014](KL-UVM-014.md) · [索引](README.md) · [KL-UVM-016 →](KL-UVM-016.md)
