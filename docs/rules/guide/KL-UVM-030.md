# KL-UVM-030　コンポーネントより先に呼ばれる pre_abort コールバック

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

IEEE 1800.2-2020 F.7.3.2 では、異常終了の処理で、状態を `UVM_CORE_PRE_ABORT` にし、コンポーネントの `pre_abort` を下位から呼んだ後に、登録した `uvm_run_test_callback` の `pre_abort` を呼びます。Accellera UVM 2020.3.2 は状態の変更と同時にコールバックを呼ぶため、コンポーネントの後始末より先になります。

![2020.3.2 → コールバック → コンポーネント → 後始末前の状態。F.7.3.2 → コンポーネント → コールバック → 後始末後の状態。各行は pre_abort を呼ぶ順です。右端はコールバックが読む状態です](figures/KL-UVM-030.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_component;
    virtual function void pre_abort(); endfunction
  endclass
  class uvm_run_test_callback;
    virtual function void pre_abort(); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class abort_report extends uvm_run_test_callback;
    bit cleaned;
    function void pre_abort();
      $display("cleaned %0d", cleaned);
    endfunction
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-030 --lang ja demo.sv
```

**13 行 19 列** に `KL-UVM-030` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| コンポーネントの後始末を見て報告する | コンポーネントの `pre_abort` の中で報告します（対照例）。どちらの順序でも、後始末の後に実行されます。 |
| コンポーネントの状態を読まない | 呼び出し順に依存しないので、確認したら waiver に記録します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -8,7 +8,7 @@
 endpackage
 module demo;
   import uvm_pkg::*;
-  class abort_report extends uvm_run_test_callback;
+  class abort_report extends uvm_component;
     bit cleaned;
     function void pre_abort();
       $display("cleaned %0d", cleaned);
```

## 検出範囲と根拠

`uvm_run_test_callback::pre_abort` を上書きしたメソッドを、宣言の位置に報告します。コールバックが何を読むかは調べません。`uvm_component::pre_abort` の上書きは対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"abort_report"` |
| `method` | `"pre_abort"` |

IEEE 1800.2-2020 F.7.3.2、F.6.2.4 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-029](KL-UVM-029.md) · [索引](README.md) · [KL-SVA-001 →](KL-SVA-001.md)
