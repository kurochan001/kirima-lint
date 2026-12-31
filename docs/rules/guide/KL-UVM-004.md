# KL-UVM-004　一度に複数のフィールド操作を指定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

`uvm_field_op::set` で `UVM_PACK` と `UVM_UNPACK` を同時に指定すると、パックとアンパックのどちらを実行するのか決まりません。ライブラリがエラーを出さない場合もあります。

![同時に指定 → PACK と UNPACK → 予約操作が 2 個 → 選択が衝突。一つだけ → PACK → 予約操作が 1 個 → パックを選択。予約ビットの位置は読み込んだライブラリの宣言から取得します。](figures/KL-UVM-004.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_policy; endclass
  class uvm_object; endclass
  typedef bit [7:0] flags_t;
  localparam flags_t UVM_PACK = 8'h10, UVM_UNPACK = 8'h20;
  class uvm_field_op;
    function void set(flags_t op, uvm_policy p=null, uvm_object rhs=null);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_field_op op;
  initial begin
    op = new();
    op.set(UVM_PACK | UVM_UNPACK);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-004 --lang ja demo.sv
```

**16 行 12 列** に `KL-UVM-004` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| パックだけを行う | 操作を `UVM_PACK` 一つにします。 |
| 往復を確認する | 一つ目の操作を完了してから `flush()` で再利用の準備をし、次の操作を指定します。フィールド登録用のフラグとは用途が違います。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -13,6 +13,6 @@
   uvm_field_op op;
   initial begin
     op = new();
-    op.set(UVM_PACK | UVM_UNPACK);
+    op.set(UVM_PACK);
   end
 endmodule
```

## 検出範囲と根拠

第 1 引数の定数値を、読み込んだ `uvm_pkg` の COPY、COMPARE、PRINT、RECORD、PACK、UNPACK、SET の各操作ビットと照合します。同じビットの別名、ユーザー定義のビット、実行時にしか分からない値は数に加えません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_field_op"` |
| `method` | `"set"` |
| `operations` | `["UVM_PACK", "UVM_UNPACK"]` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 5.7.2.2 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_values.cpp) · [回帰試験](../../../tests/test_uvm_values.py)

---

[← KL-UVM-003](KL-UVM-003.md) · [索引](README.md) · [KL-UVM-005 →](KL-UVM-005.md)
