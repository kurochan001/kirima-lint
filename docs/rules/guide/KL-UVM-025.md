# KL-UVM-025　virtual でないライブラリのメソッドを隠す定義

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

ライブラリのメソッドが virtual でないと、派生クラスで同じ名前のメソッドを定義しても上書きにならず、隠すだけです。基底クラスのハンドルから呼ぶと、ライブラリのメソッドが実行されます。IEEE 1800.2-2020 C.2.4.4.7、C.2.4.4.8 は `uvm_resource_pool` の `lookup_regex` と `lookup_scope` を virtual と定めていますが、Accellera UVM 2020.3.2 の宣言には virtual がありません。

![virtual なし → pool.lookup_scope → 基底の型で選ぶ → ライブラリの処理。virtual あり → pool.lookup_scope → 実体の型で選ぶ → 派生クラスの処理。IEEE 1800.2-2020 C.2.4.4.8 は lookup_scope を virtual と定めています](figures/KL-UVM-025.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_resource_pool;
    function int lookup_scope(string scope); return 0; endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class scoped_pool extends uvm_resource_pool;
    function int lookup_scope(string scope); return 1; endfunction
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-025 --lang ja demo.sv
```

**9 行 18 列** に `KL-UVM-025` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 基底クラスのハンドルから独自の処理を呼ぶ | ライブラリのメソッドが virtual でない限り届きません。別の名前のメソッドにして、派生クラスの型から呼び出します（対照例）。 |
| 派生クラスの型からだけ呼ぶ | 隠すことが意図どおりなら、呼び出し側がすべて派生クラスの型を使っているか確認します。 |
| 規格どおりの多態を前提にする | 規格が virtual と定めるメソッドでも、使うライブラリの宣言を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -6,6 +6,6 @@
 module demo;
   import uvm_pkg::*;
   class scoped_pool extends uvm_resource_pool;
-    function int lookup_scope(string scope); return 1; endfunction
-  endclass
+    function int lookup_local_scope(string scope); return 1; endfunction
+  endclass
 endmodule
```

## 検出範囲と根拠

`uvm_pkg` 外のクラスが宣言したメソッドについて、最も近い基底クラスの同名メソッドを調べます。そのメソッドが `uvm_pkg` 内にあり、virtual でない場合に指摘します。static、local、コンストラクタ、組み込みメソッド、`pre_randomize` と `post_randomize` は除きます。`uvm_sequence_library_utils` のようにマクロが宣言するメソッドも除きます。解析するライブラリの宣言を読むため、そのライブラリが virtual と宣言していれば指摘しません。たとえば `uvm_port_base` の `get_connected_to` と `get_provided_to` は、5.5.2.9、5.5.2.10 では `pure virtual` ですが、Accellera 2020.3.2 では virtual ではありません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `base` | `"uvm_resource_pool"` |
| `class` | `"scoped_pool"` |
| `method` | `"lookup_scope"` |

IEEE 1800-2023 8.20 節、IEEE 1800.2-2020 5.5.2.9、5.5.2.10、C.2.4.4.7、C.2.4.4.8 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-024](KL-UVM-024.md) · [索引](README.md) · [KL-UVM-026 →](KL-UVM-026.md)
