# KL-UVM-006　アイテムの代わりに null やシーケンスを渡す

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

`start_item` と `finish_item` はシーケンスアイテムを受け取ります。シーケンス自身も型の上ではアイテムを継承しているため、誤った引数がコンパイルを通ることがあります。

![誤った対象 → start_item → 引数は null → 送る実体がない。アイテム → start_item → 生成済みの req → アイテムを渡す。シーケンスを起動するメソッドは start です。](figures/KL-UVM-006.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_sequence_item; endclass
  class uvm_sequencer_base; endclass
  class uvm_sequence_base extends uvm_sequence_item;
    task start_item(uvm_sequence_item item, int prio=-1,
                    uvm_sequencer_base seqr=null);
    endtask
    task finish_item(uvm_sequence_item item, int prio=-1); endtask
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class traffic extends uvm_sequence_base;
    task body();
      uvm_sequence_item req = new();
      start_item(null);
      finish_item(req);
    endtask
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-006 --lang ja demo.sv
```

**16 行 18 列** に `KL-UVM-006` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| アイテムを送る | 生成済みのアイテムを渡し、同じアイテムで `finish_item` を呼びます。 |
| 子シーケンスを起動する | `start` に対象のシーケンサと必要な親シーケンスを指定します。親のコールバックや優先度も確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -13,7 +13,7 @@
   class traffic extends uvm_sequence_base;
     task body();
       uvm_sequence_item req = new();
-      start_item(null);
+      start_item(req);
       finish_item(req);
     endtask
   endclass
```

## 検出範囲と根拠

第 1 引数の `null` リテラルと、暗黙変換前の型が `uvm_sequence_base` またはその派生型の値を調べます。通常のアイテムハンドルの実行時の中身や `start(null)` は対象外です。

`` `uvm_do ``、`` `uvm_send ``、`` `uvm_rand_send `` はシーケンスも受け取れます。ライブラリは、`is_item()` が真のとき、または `uvm_sequence_base` への `$cast` に失敗したときだけ `start_item` を呼びます。同じオブジェクトをこの条件で調べた分岐は、利用者が書いたものも含めて除きます。`if (child != null && child.is_item())` のように `&&`、`||`、`&&&` で組み合わせた条件でも、その分岐でアイテムと決まれば除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argumentKind` | `"null"` |
| `argumentType` | `"null"` |
| `class` | `"uvm_sequence_base"` |
| `method` | `"start_item"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 14.2.6.2–3 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_sequences.cpp) · [回帰試験](../../../tests/test_uvm_sequences.py)

---

[← KL-UVM-005](KL-UVM-005.md) · [索引](README.md) · [KL-UVM-007 →](KL-UVM-007.md)
