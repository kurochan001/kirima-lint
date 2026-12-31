# KL-UVM-008　終端ターゲットからの TLM-2 接続

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

TLM-2 の終端ターゲットソケットは接続先です。`target.connect(initiator)` のように終端側を呼び出し元にすると、メソッドが存在しても接続方向が不正です。

![終端から → target → connect → 呼び出し元が不正。開始側から → initiator → connect → target を指定。ブロッキング型とノンブロッキング型の両方を検査します。](figures/KL-UVM-008.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class socket; endclass
  class uvm_tlm_b_target_socket #(type T=int) extends socket;
    function void connect(socket other); endfunction
  endclass
  class uvm_tlm_b_initiator_socket #(type T=int) extends socket;
    function void connect(socket other); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_tlm_b_initiator_socket#() initiator;
  uvm_tlm_b_target_socket#() target;
  initial begin
    initiator = new();
    target = new();
    target.connect(initiator);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-008 --lang ja demo.sv
```

**17 行 5 列** に `KL-UVM-008` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 終端同士を接続する | 接続可能な組み合わせを確認し、イニシエータ側からターゲットを指定します。 |
| 階層をまたぐ | パススルーソケットの役割と接続可能な型を確認します。引数を入れ替えるだけでは解決しない場合があります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -14,6 +14,6 @@
   initial begin
     initiator = new();
     target = new();
-    target.connect(initiator);
+    initiator.connect(target);
   end
 endmodule
```

## 検出範囲と根拠

`uvm_tlm_b_target_socket` と `uvm_tlm_nb_target_socket` が宣言した `connect` を調べます。引数として渡すターゲット、パススルー型、利用者が別に定義したメソッドは除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `blocking` | `true` |
| `class` | `"uvm_tlm_b_target_socket"` |
| `method` | `"connect"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 12.3.5.1.4、12.3.5.3.4 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_contracts.cpp) · [回帰試験](../../../tests/test_uvm_contracts.py)

---

[← KL-UVM-007](KL-UVM-007.md) · [索引](README.md) · [KL-UVM-009 →](KL-UVM-009.md)
