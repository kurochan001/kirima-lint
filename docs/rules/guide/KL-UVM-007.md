# KL-UVM-007　default_sequence にアイテム型を登録

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

`default_sequence` に要求データの型を渡すと、シーケンスを起動できない場合があります。ラッパーの型が合っていても、登録先のクラスがシーケンスかどうかを確認します。

![アイテム型 → packet → 登録型を解決 → 起動できない候補。シーケンス型 → traffic → 登録型を解決 → 基底型を満たす。最終的に生成される型はファクトリの設定にも依存します。](figures/KL-UVM-007.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_object; endclass
  class uvm_component extends uvm_object; endclass
  class uvm_sequence_item extends uvm_object; endclass
  class uvm_sequence_base extends uvm_sequence_item; endclass
  class uvm_object_wrapper; endclass
  class uvm_object_registry #(type T) extends uvm_object_wrapper; endclass
  class uvm_config_db #(type T);
    static function void set(uvm_component parent, string path, string key, T value);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class packet extends uvm_sequence_item;
    static function uvm_object_registry#(packet) get_type(); return null; endfunction
  endclass
  class traffic extends uvm_sequence_base;
    static function uvm_object_registry#(traffic) get_type(); return null; endfunction
  endclass
  initial uvm_config_db#(uvm_object_wrapper)::set(
    null, "env.sqr.main_phase", "default_sequence", packet::get_type());
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-007 --lang ja demo.sv
```

**22 行 53 列** に `KL-UVM-007` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 既定の刺激を設定する | `uvm_sequence_base` の派生型を登録します。対象のシーケンサとフェーズのパスも確認します。 |
| 意図的に置き換える | 実行時のファクトリ置換によって生成される型を確認します。静的な登録型と異なる場合があります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -19,5 +19,5 @@
     static function uvm_object_registry#(traffic) get_type(); return null; endfunction
   endclass
   initial uvm_config_db#(uvm_object_wrapper)::set(
-    null, "env.sqr.main_phase", "default_sequence", packet::get_type());
+    null, "env.sqr.main_phase", "default_sequence", traffic::get_type());
 endmodule
```

## 検出範囲と根拠

`uvm_config_db#(uvm_object_wrapper)::set` でキーが文字列リテラル `"default_sequence"`、値が標準のオブジェクト登録型を返す直接の `get_type()` の場合を調べます。動的なキー、変数経由のラッパー、実行時のファクトリ置換は判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_config_db"` |
| `field` | `"default_sequence"` |
| `method` | `"set"` |
| `package` | `"uvm_pkg"` |
| `registeredType` | `"packet"` |

IEEE 1800.2-2020 15.3.5 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_sequences.cpp) · [回帰試験](../../../tests/test_uvm_sequences.py)

---

[← KL-UVM-006](KL-UVM-006.md) · [索引](README.md) · [KL-UVM-008 →](KL-UVM-008.md)
