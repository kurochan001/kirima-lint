# KL-UVM-019　レジスタ項目で要素数以上の添字を指定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`uvm_reg_item` で要素数を 2 にした直後は 0 と 1 が有効です。範囲外への書き込みで自動拡張する実装に頼ると、Kirima UVM の修正モードでは警告とともに書き込みが無視されます。読み出しでは警告と 0 が返ります。

![範囲外 → 要素数 2 → 添字 2 → 書き込みを無視。範囲内 → 要素数 2 → 添字 1 → 2 番目に書く。要素数は有効な最大添字より 1 大きくなります](figures/KL-UVM-019.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_reg_item;
    function void set_value_size(int unsigned sz); endfunction
    function void set_value(int value, int unsigned idx = 0); endfunction
    function int get_value(int unsigned idx = 0); return 0; endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_reg_item item = new();
    item.set_value_size(2);
    item.set_value(8, 2);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-019 --lang ja demo.sv
```

**13 行 5 列** に `KL-UVM-019` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 既存の最後の要素に書く | 添字を 1 にします。 |
| 3 番目の要素に書く | 先に要素数を 3 以上にします。拡張時の既存データの扱いも確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -10,6 +10,6 @@
   initial begin
     automatic uvm_reg_item item = new();
     item.set_value_size(2);
-    item.set_value(8, 2);
+    item.set_value(8, 1);
   end
 endmodule
```

## 検出範囲と根拠

同じ変数への `set_value_size` と `set_value` または `get_value` が連続し、要素数と添字が既知の場合です。省略した添字は 0 です。別名や分岐先は追いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `index` | `2` |
| `method` | `"set_value"` |
| `object` | `"item"` |
| `size` | `2` |

IEEE 1800.2-2020 19.1.1.2.4 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_state.cpp) · [回帰試験](../../../tests/test_kirima_state.py)

---

[← KL-UVM-018](KL-UVM-018.md) · [索引](README.md) · [KL-UVM-020 →](KL-UVM-020.md)
