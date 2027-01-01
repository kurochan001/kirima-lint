# KL-UVM-026　重大度と ID ごとの設定の後のリセット

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

IEEE 1800.2-2020 6.3.8.3 では、`reset_report_handler` は報告ハンドラを既定の設定に戻し、上書きの設定も消します。Accellera UVM 2020.3.2 は、重大度と ID の組み合わせごとの上書き、動作、詳細度を保持します。リセット後も元の設定が残るため、後の報告の扱いが変わります。

![2020.3.2 → ID の重大度を変更 → reset_report_handler → 変更が残る。6.3.8.3 → ID の重大度を変更 → reset_report_handler → 既定値に戻る。重大度と ID ごとの動作と詳細度も、2020.3.2 では残ります](figures/KL-UVM-026.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  typedef enum {UVM_INFO, UVM_WARNING, UVM_ERROR, UVM_FATAL} uvm_severity;
  class uvm_report_object;
    function void set_report_severity_id_override(uvm_severity from, string id,
                                                  uvm_severity to); endfunction
    function void reset_report_handler(); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_report_object reporter = new();
    reporter.set_report_severity_id_override(UVM_ERROR, "CFG", UVM_WARNING);
    reporter.reset_report_handler();
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-026 --lang ja demo.sv
```

**14 行 5 列** に `KL-UVM-026` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 既定値から始めて一部だけ変える | リセットを先に呼び、その後に設定します（対照例）。 |
| リセットで前の設定を消す | Accellera 2020.3.2 では消えません。リセットの後に、同じ重大度と ID へ既定の重大度・動作・詳細度を設定し直します。この規則は再設定を追わないため、確認したら waiver に記録します。 |
| オブジェクトごとに設定を分ける | 別の `uvm_report_object` を使えば、前の設定の影響を受けません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -10,7 +10,7 @@
   import uvm_pkg::*;
   initial begin
     automatic uvm_report_object reporter = new();
-    reporter.set_report_severity_id_override(UVM_ERROR, "CFG", UVM_WARNING);
-    reporter.reset_report_handler();
+    reporter.reset_report_handler();
+    reporter.set_report_severity_id_override(UVM_ERROR, "CFG", UVM_WARNING);
   end
 endmodule
```

## 検出範囲と根拠

同じ文の並びで、`set_report_severity_id_override`、`set_report_severity_id_action`、`set_report_severity_id_verbosity` の後に、同じ変数または `this` の `reset_report_handler()` が続く場合です。途中で変数に代入すると追跡をやめます。重大度だけ、ID だけの設定と、共有したハンドラは対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `object` | `"reporter"` |
| `setting` | `"set_report_severity_id_override"` |

IEEE 1800.2-2020 6.3.4.4、6.3.5.2、6.3.7、6.3.8.3 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-025](KL-UVM-025.md) · [索引](README.md) · [KL-UVM-027 →](KL-UVM-027.md)
