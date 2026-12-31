# KL-UVM-005　パッカーの入出力幅を超える指定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **助言**

`pack_field_int` の入力が 64 ビットなら、サイズに 65 を渡しても 65 ビット目は渡せません。アンパック時はメソッドの戻り値の型が上限です。

![サイズ 65 → 65 ビットを要求 → 入力は 64 ビット → 1 ビット不足。サイズ 64 → 64 ビットを要求 → 入力は 64 ビット → 幅が一致。ここで確認するのは一度の呼び出しで受け渡す幅です。](figures/KL-UVM-005.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_packer;
    function void pack_field_int(bit [63:0] value, int size);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_packer p;
  initial begin
    p = new();
    p.pack_field_int(64'h42, 65);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-005 --lang ja demo.sv
```

**12 行 30 列** に `KL-UVM-005` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 64 ビットだけを渡す | サイズを 64 にそろえます。 |
| 65 ビットを保持する | 実際の引数も広げ、幅の足りる `pack_field` を選ぶか分割します。復元側の順序とビット数を合わせます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,6 +9,6 @@
   uvm_packer p;
   initial begin
     p = new();
-    p.pack_field_int(64'h42, 65);
+    p.pack_field_int(64'h42, 64);
   end
 endmodule
```

## 検出範囲と根拠

対象は `pack_field_int`、`pack_field`、`unpack_field_int`、`unpack_field` です。サイズが正の定数で宣言幅を超えるときに報告します。動的な幅や定数条件で選ばれない経路は除きます。パッカー全体の残容量は調べません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `capacity` | `64` |
| `class` | `"uvm_packer"` |
| `method` | `"pack_field_int"` |
| `package` | `"uvm_pkg"` |
| `size` | `65` |

IEEE 1800.2-2020 16.5.4.8–9、16.5.4.16–17 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/uvm_values.cpp) · [回帰試験](../../../tests/test_uvm_values.py)

---

[← KL-UVM-004](KL-UVM-004.md) · [索引](README.md) · [KL-UVM-006 →](KL-UVM-006.md)
