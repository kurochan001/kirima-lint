# KL-UVM-021　トランザクション途中の記録設定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`accept_tr` か `begin_tr` の後、`end_tr` より前に記録設定を変えると、Kirima UVM の修正モードではエラーになります。元の実装では途中で無効化すると記録が閉じられない場合があります。

![処理の途中 → begin_tr → disable_recording → 設定時にエラー。処理を終了 → begin_tr → end_tr → 記録設定を変更。受理から終了までの間は記録設定を維持します](figures/KL-UVM-021.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_transaction;
    function int begin_tr(time t = 0, int parent = 0); return 0; endfunction
    function void accept_tr(time t = 0); endfunction
    function void end_tr(); endfunction
    function void disable_recording(); endfunction
    function void enable_recording(int stream); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_transaction tr = new();
    int h;
    h = tr.begin_tr();
    tr.disable_recording();
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-021 --lang ja demo.sv
```

**16 行 5 列** に `KL-UVM-021` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 現在の記録を残す | `end_tr` を呼び、記録を終えてから設定を変えます。 |
| 今回から記録しない | 受理や開始より前に記録を無効にします。すでに開始した処理には適用できません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -13,6 +13,7 @@
     automatic uvm_transaction tr = new();
     int h;
     h = tr.begin_tr();
+    tr.end_tr();
     tr.disable_recording();
   end
 endmodule
```

## 検出範囲と根拠

同じ変数の受理・開始直後に `enable_recording` または `disable_recording` が続く場合です。継承したメソッドも対象です。分岐、時刻をまたぐ処理や別名は追いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `after` | `"begin_tr"` |
| `method` | `"disable_recording"` |
| `object` | `"tr"` |

IEEE 1800.2-2020 5.4.2.9、5.4.2.10 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_state.cpp) · [回帰試験](../../../tests/test_kirima_state.py)

---

[← KL-UVM-020](KL-UVM-020.md) · [索引](README.md) · [KL-SVA-001 →](KL-SVA-001.md)
