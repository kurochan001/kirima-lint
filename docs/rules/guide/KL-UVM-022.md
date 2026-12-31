# KL-UVM-022　レジスタ試験の一括除外

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

`NO_REG_TESTS` を登録すると複数の組込みレジスタ試験が対象を飛ばします。Accellera UVM 2020.3.2 では登録の有無を見る処理があるため、値を 0 に変えるだけでは除外を解除できません。

![一括除外 → SCRATCH → NO_REG_TESTS → 他の試験も除外。個別除外 → SCRATCH → ビット単位のみ → 他の試験を残す。除外する理由と代替試験をレジスタごとに残します。](figures/KL-UVM-022.svg)

## 検出例

この例の `uvm_pkg` は、静的解析で呼び出しを識別するための最小宣言です。[実ライブラリでの確認方法](../../EVALUATION.ja.md#verification)も掲載しています。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_resource_db #(type T = bit);
    static function void set(string scope, string name, T val); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial uvm_resource_db#(bit)::set("REG::dut.scratch", "NO_REG_TESTS", 1);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-022 --lang ja demo.sv
```

**8 行 58 列** に `KL-UVM-022` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 特定の試験だけ外す | 必要な組込みシーケンスに対応した名前を使います。例ではビットバッシュだけを外します。 |
| 全試験から外す | 揮発や副作用を理由に外す範囲を明示し、専用試験で確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -5,5 +5,5 @@
 endpackage
 module demo;
   import uvm_pkg::*;
-  initial uvm_resource_db#(bit)::set("REG::dut.scratch", "NO_REG_TESTS", 1);
+  initial uvm_resource_db#(bit)::set("REG::dut.scratch", "NO_REG_BIT_BASH_TEST", 1);
 endmodule
```

## 検出範囲と根拠

`REG::` スコープの `uvm_resource_db::set` と簡単なラッパーを調べます。条件付きの登録も対象です。実行中に登録されたか、除外が不適切かは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `resource` | `"NO_REG_TESTS"` |
| `scopePrefix` | `"REG::"` |
| `viaHelper` | `false` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_uvm.cpp) · [回帰試験](../../../tests/test_verify_uvm.py)

---

[← KL-UVM-021](KL-UVM-021.md) · [索引](README.md) · [KL-UVM-023 →](KL-UVM-023.md)
