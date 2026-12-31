# KL-UVM-020　生成した空キューからの取り出し

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

空の `uvm_queue` から取り出すと要素型に応じた既定値が返ります。`int` では有効な 0 と区別できません。Kirima UVM の修正モードでは `QUEUEPOP` の警告も発生します。

![空のまま → new() → pop_front() → 既定値 0。データ投入後 → push_back(7) → pop_front() → 格納した 7。戻り値の比較だけでは空だったかを判断できません](figures/KL-UVM-020.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_queue #(type T = int);
    function T pop_front(); return 0; endfunction
    function T pop_back(); return 0; endfunction
    function void push_back(T value); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_queue #(int) q = new();
    $display("%d", q.pop_front());
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-020 --lang ja demo.sv
```

**12 行 20 列** に `KL-UVM-020` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| データを取り出したい | 先にデータを追加するか、`size()` が正のときに取り出します。 |
| 空の動作を検証する | 警告の有無と戻り値を別々に確認します。想定する警告だけを捕捉します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,6 +9,7 @@
   import uvm_pkg::*;
   initial begin
     automatic uvm_queue #(int) q = new();
+    q.push_back(7);
     $display("%d", q.pop_front());
   end
 endmodule
```

## 検出範囲と根拠

宣言で生成した自動変数の `pop_front` と `pop_back` を調べます。他の参照、複数参照、分岐、待ちなどで空と確認できなくなると追跡を止めます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `method` | `"pop_front"` |
| `queue` | `"q"` |
| `size` | `0` |

IEEE 1800.2-2020 11.3.2.8、11.3.2.9 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_state.cpp) · [回帰試験](../../../tests/test_kirima_state.py)

---

[← KL-UVM-019](KL-UVM-019.md) · [索引](README.md) · [KL-UVM-021 →](KL-UVM-021.md)
