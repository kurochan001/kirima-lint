# KL-UVM-029　使われない MAM の割り当て設定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

IEEE 1800.2-2020 18.12.2.1、18.12.2.2 では、`THRIFTY` は解放した領域の再利用、`NEARBY` は既存の領域の近くへの配置を指定します。Accellera UVM 2020.3.2 は両方を宣言していますが、既定の割り当てポリシーは `mode` と `locality` を参照しません。ライブラリのコメントにも未実装と書かれています。

![2020.3.2 → mode = THRIFTY → 既定のポリシー → 設定を読まない。18.12.2.1 → mode = THRIFTY → 解放した領域を探す → 再利用する。locality の NEARBY も、2020.3.2 では読まれません](figures/KL-UVM-029.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_mem_mam;
    typedef enum {GREEDY, THRIFTY} alloc_mode_e;
    typedef enum {BROAD, NEARBY} locality_e;
  endclass
  class uvm_mem_mam_cfg;
    rand uvm_mem_mam::alloc_mode_e mode;
    rand uvm_mem_mam::locality_e locality;
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_mem_mam_cfg cfg = new();
    cfg.mode = uvm_mem_mam::THRIFTY;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-029 --lang ja demo.sv
```

**15 行 16 列** に `KL-UVM-029` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 解放した領域を再利用させる | `reserve_region` で位置を指定するか、独自の `uvm_mem_mam_policy` で位置を制約します。 |
| 既存の領域の近くに置く | `NEARBY` も参照されません。同じく位置を明示します。 |
| 既定の割り当てでよい | `GREEDY` と `BROAD` を使い、割り当てた位置に依存しない検査にします（対照例）。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -12,6 +12,6 @@
   import uvm_pkg::*;
   initial begin
     automatic uvm_mem_mam_cfg cfg = new();
-    cfg.mode = uvm_mem_mam::THRIFTY;
+    cfg.mode = uvm_mem_mam::GREEDY;
   end
 endmodule
```

## 検出範囲と根拠

`uvm_pkg` の `uvm_mem_mam` が宣言する `THRIFTY` と `NEARBY` を参照する箇所です。代入と制約の両方を対象にします。同じ名前の利用者の列挙値は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `field` | `"mode"` |
| `value` | `"THRIFTY"` |

IEEE 1800.2-2020 18.12.2.1、18.12.2.2 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-028](KL-UVM-028.md) · [索引](README.md) · [KL-UVM-030 →](KL-UVM-030.md)
