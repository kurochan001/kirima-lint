# KL-UVM-013　比較の不一致表示を 0 件に設定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`uvm_comparer.set_show_max(0)` は、Accellera UVM 2020.3.2 では無制限、Kirima UVM の修正モードではフィールド別の表示を 0 件にします。比較の成否や不一致件数は表示上限とは別に管理されます。

![Accellera 版 → 上限 0 → 3 件不一致 → 3 件を表示。Kirima 修正版 → 上限 0 → 3 件不一致 → 個別表示は 0 件。個別のメッセージ数と不一致件数を区別してください](figures/KL-UVM-013.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_comparer;
    function void set_show_max(int unsigned show_max); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_comparer cmp;
  initial begin
    cmp = new();
    cmp.set_show_max(0);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-013 --lang ja demo.sv
```

**11 行 22 列** に `KL-UVM-013` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 最初の違いを見たい | 上限を 1 以上に設定し、比較結果も検査します。 |
| 大量のログを抑えたい | 0 の動作を使う版で確認し、比較の戻り値や件数で合否を決めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -8,6 +8,6 @@
   uvm_comparer cmp;
   initial begin
     cmp = new();
-    cmp.set_show_max(0);
+    cmp.set_show_max(1);
   end
 endmodule
```

## 検出範囲と根拠

引数が変換後に既知の定数 0 になるメソッド呼び出しが対象です。比較の実行やメッセージの有無までは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"uvm_comparer"` |
| `method` | `"set_show_max"` |
| `package` | `"uvm_pkg"` |
| `value` | `0` |

IEEE 1800.2-2020 16.3.5.1、16.3.3.7 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_reporting.cpp) · [回帰試験](../../../tests/test_kirima_reporting.py)

---

[← KL-UVM-012](KL-UVM-012.md) · [索引](README.md) · [KL-UVM-014 →](KL-UVM-014.md)
