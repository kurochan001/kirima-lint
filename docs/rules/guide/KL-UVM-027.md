# KL-UVM-027　end_of_elaboration_phase で報告するエラー

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

IEEE 1800.2-2020 F.7.3.6 では、root の `end_of_elaboration_phase` でエラー数を調べ、1 件以上なら start_of_simulation の前に致命的エラーで止めます。root はコンポーネントより後にこのフェーズを実行するため、子のエラーも数えます。Accellera UVM 2020.3.2 はフェーズの開始時に数えるので、このフェーズ中のエラーでは止まりません。

![2020.3.2 → 開始時に数える → 子がエラーを報告 → 実行を続ける。F.7.3.6 → 子がエラーを報告 → root が最後に数える → 開始前に停止。build_phase と connect_phase のエラーは、どちらでも開始前に止まります](figures/KL-UVM-027.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_phase; endclass
  class uvm_component;
    virtual function void end_of_elaboration_phase(uvm_phase phase); endfunction
    function void uvm_report_error(string id, string message); endfunction
    function void uvm_report_fatal(string id, string message); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class env extends uvm_component;
    bit configured;
    function void end_of_elaboration_phase(uvm_phase phase);
      if (!configured) uvm_report_error("CFG", "missing configuration");
    endfunction
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-027 --lang ja demo.sv
```

**14 行 24 列** に `KL-UVM-027` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| この段階でしか分からない誤りで止める | 致命的エラー `uvm_report_fatal` にします（対照例）。 |
| 設定の誤りで止める | build_phase や connect_phase で報告すれば、どちらの実装でも start_of_simulation の前に止まります。 |
| 実行は続けて結果だけ不合格にする | エラーのままでよく、最後の集計で不合格になることを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -11,7 +11,7 @@
   class env extends uvm_component;
     bit configured;
     function void end_of_elaboration_phase(uvm_phase phase);
-      if (!configured) uvm_report_error("CFG", "missing configuration");
+      if (!configured) uvm_report_fatal("CFG", "missing configuration");
     endfunction
   endclass
 endmodule
```

## 検出範囲と根拠

`uvm_component::end_of_elaboration_phase` を上書きしたメソッドの中の `uvm_report_error` です。`` `uvm_error `` の展開も含みます。同じオブジェクトのメソッドを呼ぶ場合は、`uvm_pkg` 外のメソッドに限って中をたどり、呼び出し位置に報告して `via` にメソッド名を記録します。`super` の呼び出しと、定数で無効と分かる分岐は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"env"` |
| `phase` | `"end_of_elaboration_phase"` |

IEEE 1800.2-2020 F.7.3.6 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-026](KL-UVM-026.md) · [索引](README.md) · [KL-UVM-028 →](KL-UVM-028.md)
