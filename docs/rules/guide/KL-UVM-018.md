# KL-UVM-018　バス操作の種別でバーストを判定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

バースト全体の種別は `uvm_reg_item` に残ります。一方、アダプタに届く `uvm_reg_bus_op.kind` は Kirima UVM の修正モードで各ビートの `UVM_READ` または `UVM_WRITE` になります。

![Accellera 版 → バースト書込 → UVM_BURST_WRITE → 条件が真。Kirima 修正版 → 同じ書き込み → UVM_WRITE → 条件が偽。転送全体と 1 回のバス操作を分けて考えます](figures/KL-UVM-018.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  typedef enum { UVM_READ, UVM_WRITE, UVM_BURST_READ, UVM_BURST_WRITE } uvm_access_e;
  typedef struct { uvm_access_e kind; } uvm_reg_bus_op;
endpackage
module demo;
  import uvm_pkg::*;
  function automatic bit is_write(uvm_reg_bus_op op);
    return op.kind == UVM_BURST_WRITE;
  endfunction
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-018 --lang ja demo.sv
```

**8 行 23 列** に `KL-UVM-018` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 書き込みをすべて扱う | 通常とバーストの両方を集合に含めます。 |
| バースト全体を識別する | 親のレジスタ項目を参照します。ビート単独からは全体の種類を復元できません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,6 +5,6 @@
 module demo;
   import uvm_pkg::*;
   function automatic bit is_write(uvm_reg_bus_op op);
-    return op.kind == UVM_BURST_WRITE;
+    return op.kind inside {UVM_WRITE, UVM_BURST_WRITE};
   endfunction
 endmodule
```

## 検出範囲と根拠

バーストの列挙値との等価・不等価比較と通常の `case` が対象です。対応する通常の種別を同じ項目に列挙した `case` と `inside` は除外します。`op.kind == UVM_WRITE || op.kind == UVM_BURST_WRITE` のように、同じ `||`（不等価比較では `&&`）の条件で通常の種別も比べる式も同様です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `beatKind` | `"UVM_WRITE"` |
| `burstKind` | `"UVM_BURST_WRITE"` |
| `member` | `"kind"` |
| `package` | `"uvm_pkg"` |
| `type` | `"uvm_reg_bus_op"` |

IEEE 1800.2-2020 19.1.2.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_adapter.cpp) · [回帰試験](../../../tests/test_kirima_adapter.py)

---

[← KL-UVM-017](KL-UVM-017.md) · [索引](README.md) · [KL-UVM-019 →](KL-UVM-019.md)
