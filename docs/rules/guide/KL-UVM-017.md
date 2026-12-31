# KL-UVM-017　端数ビットを落とすバイト数計算

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

20 ビットを 8 ビットずつ転送すると、最後の有効ビットは 4 ビットです。Kirima UVM の修正モードで `n_bits` が 4 になると、8 で整数除算した結果は 0 です。

![切り捨て → n_bits = 4 → 4 ÷ 8 → 0 バイト。切り上げ → n_bits = 4 → (4 + 7) ÷ 8 → 1 バイト。有効ビット数と格納するバイト数は単位が違います](figures/KL-UVM-017.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  typedef struct { int n_bits; } uvm_reg_bus_op;
endpackage
module demo;
  import uvm_pkg::*;
  function automatic int byte_count(uvm_reg_bus_op op);
    return op.n_bits / 8;
  endfunction
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-017 --lang ja demo.sv
```

**7 行 22 列** に `KL-UVM-017` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 端数も格納する | 非負で加算があふれない幅なら `(n_bits + 7) / 8` で切り上げます。 |
| 完全なバイトだけを数える | 切り捨てを残し、残りのビットを扱う箇所と意図を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,6 +4,6 @@
 module demo;
   import uvm_pkg::*;
   function automatic int byte_count(uvm_reg_bus_op op);
-    return op.n_bits / 8;
+    return (op.n_bits + 7) / 8;
   endfunction
 endmodule
```

## 検出範囲と根拠

`uvm_reg_bus_op.n_bits` を 8 で割るか 3 ビット右シフトする整数式を示します。右辺はリテラルかパラメータです。実際の転送幅は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bitsPerByte` | `8` |
| `member` | `"n_bits"` |
| `operator` | `"/"` |
| `package` | `"uvm_pkg"` |
| `type` | `"uvm_reg_bus_op"` |

IEEE 1800.2-2020 19.1.2.4 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_adapter.cpp) · [回帰試験](../../../tests/test_kirima_adapter.py)

---

[← KL-UVM-016](KL-UVM-016.md) · [索引](README.md) · [KL-UVM-018 →](KL-UVM-018.md)
