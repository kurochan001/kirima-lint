# KL-UVM-009　仮想クラスであるレジスタシーケンスの直接生成

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

IEEE 1800.2 では `uvm_reg_mem_built_in_seq` は仮想クラスです。具象クラスとして宣言したライブラリで直接生成できても、別の実装ではコンパイルが止まることがあります。

![直接生成 → 規格上の仮想型 → new() → 実装に依存。派生型で生成 → 具象クラス → new() → 基底型で参照可。コンパイラが直接生成を拒否する場合、同じ問題の助言は重ねません。](figures/KL-UVM-009.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_reg_sequence #(type T=int); endclass
  class uvm_reg_mem_built_in_seq extends uvm_reg_sequence#(); endclass
endpackage
module demo;
  import uvm_pkg::*;
  class concrete extends uvm_reg_mem_built_in_seq; endclass
  uvm_reg_mem_built_in_seq seq;
  initial seq = new();
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-009 --lang ja demo.sv
```

**9 行 17 列** に `KL-UVM-009` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 移植性を確保する | 用途に合わせて具象派生クラスを宣言し、その型で生成します。 |
| 生成処理を共通化する | 基底型のハンドルで具象インスタンスを受け取ります。ファクトリの登録先は別途確認してください。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,6 +5,6 @@
 module demo;
   import uvm_pkg::*;
   class concrete extends uvm_reg_mem_built_in_seq; endclass
-  uvm_reg_mem_built_in_seq seq;
+  concrete seq;
   initial seq = new();
 endmodule
```

## 検出範囲と根拠

`uvm_pkg` の対象クラスを直接生成する式を調べます。具象派生クラス、`super.new`、マクロ展開やライブラリ内の生成は対象外です。仮想宣言に対するコンパイラエラーがある場合はそれを優先します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_reg_mem_built_in_seq"` |
| `package` | `"uvm_pkg"` |
| `standardVirtual` | `true` |

IEEE 1800.2-2020 E.8.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_contracts.cpp) · [回帰試験](../../../tests/test_uvm_contracts.py)

---

[← KL-UVM-008](KL-UVM-008.md) · [索引](README.md) · [KL-UVM-010 →](KL-UVM-010.md)
