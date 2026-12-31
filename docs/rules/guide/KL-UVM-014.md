# KL-UVM-014　応答の取りこぼしを報告しない設定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`set_response_queue_error_report_enabled(0)` を呼ぶと、満杯時に応答が捨てられてもオーバーフローのエラーを報告しません。Kirima UVM で既定値を有効にしても、明示的に無効にした箇所には効きません。

![報告なし → キュー満杯 → 応答が到着 → 破棄に気づけない。報告あり → キュー満杯 → 応答が到着 → エラーを報告。報告を有効にしても格納できる件数は増えません](figures/KL-UVM-014.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_sequence_base;
    function void set_response_queue_error_report_enabled(bit value); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class sample_seq extends uvm_sequence_base; endclass
  sample_seq seq;
  initial begin
    seq = new();
    seq.set_response_queue_error_report_enabled(0);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-014 --lang ja demo.sv
```

**12 行 49 列** に `KL-UVM-014` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべての応答を受け取る | 報告を有効にし、応答を取り出す速度とキューの深さも見直します。 |
| 破棄を意図的に試験する | 無効にする範囲を絞り、送受信件数や破棄数を別途検査します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,6 +9,6 @@
   sample_seq seq;
   initial begin
     seq = new();
-    seq.set_response_queue_error_report_enabled(0);
+    seq.set_response_queue_error_report_enabled(1);
   end
 endmodule
```

## 検出範囲と根拠

`uvm_sequence_base` の該当メソッドに定数の偽を渡す場合です。既定値のままのシーケンスや実際の応答数は調べません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_sequence_base"` |
| `method` | `"set_response_queue_error_report_enabled"` |
| `package` | `"uvm_pkg"` |
| `value` | `0` |

IEEE 1800.2-2020 14.2.7.4、14.2.7.5 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_reporting.cpp) · [回帰試験](../../../tests/test_kirima_reporting.py)

---

[← KL-UVM-013](KL-UVM-013.md) · [索引](README.md) · [KL-UVM-015 →](KL-UVM-015.md)
