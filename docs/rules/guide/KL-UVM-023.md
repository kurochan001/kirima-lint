# KL-UVM-023　期待値の照合を残して終了するテスト

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

期待値を 1 件ずつ追加し、2 件たまったときだけ 1 件取り出します。8 回反復すると取り出せるのは 7 件で、最後の 1 件が残ります。

![照合を残す → 8 件を投入 → 7 件を消費 → 1 件が残る。残りを消費 → 8 件を投入 → 最後も取り出す → 残り 0 件。実際のテストでは最後の応答を待ち、期待値と照合してから終了します。](figures/KL-UVM-023.svg)

## 検出例

この例の `uvm_pkg` は、静的解析で呼び出しを識別するための最小宣言です。[実ライブラリでの確認方法](../../EVALUATION.ja.md#verification)も掲載しています。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_object; endclass
  class uvm_phase;
    function void raise_objection(uvm_object obj); endfunction
    function void drop_objection(uvm_object obj); endfunction
  endclass
  class uvm_component extends uvm_object; endclass
endpackage
module demo;
  import uvm_pkg::*;
  class test extends uvm_component;
    int pending[$], value;
    task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      repeat (8) begin
        pending.push_back(value);
        if (pending.size() == 2) value = pending.pop_front();
      end
      phase.drop_objection(this);
    endtask
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-023 --lang ja demo.sv
```

**19 行 7 列** に `KL-UVM-023` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 一定の応答遅延 | 最後の出力を待って残りも照合します。例ではキューの増減に絞って示します。 |
| 応答の遅れが変動する | 投入数と完了数を別に管理し、上限時間を設けて終了を判定します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -16,6 +16,7 @@
         pending.push_back(value);
         if (pending.size() == 2) value = pending.pop_front();
       end
+      value = pending.pop_front();
       phase.drop_objection(this);
     endtask
   endclass
```

## 検出範囲と根拠

`run_phase` の末尾で一定回数の反復中に `push_back` し、2 以上のしきい値で `pop_front` して直後に `drop_objection(this)` する形を調べます。別途取り出す処理や並行処理全体の完了は解析しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `consumer` | `"pop_front"` |
| `queue` | `"pending"` |
| `threshold` | `2` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_uvm.cpp) · [回帰試験](../../../tests/test_verify_uvm.py)

---

[← KL-UVM-022](KL-UVM-022.md) · [索引](README.md) · [KL-UVM-024 →](KL-UVM-024.md)
