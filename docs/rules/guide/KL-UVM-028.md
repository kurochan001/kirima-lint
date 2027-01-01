# KL-UVM-028　uvm_reg_cbs の encode と decode の上書き

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **助言**

IEEE 1800.2-2020 18.11.2.7、18.11.2.8 では、バックドアアクセスの値を登録順に `encode`、逆順に `decode` へ渡し、変更を次の呼び出しへ引き継ぎます。Accellera UVM 2020.3.2 は呼び出しごとに値の配列をコピーして渡し、結果を書き戻しません。上書きした変換は、書き込む値にも読み出した値にも反映されません。

![2020.3.2 → 配列のコピーを渡す → 0x13 を 0x0C に → 0x13 を書く。18.11.2.7 → 配列を順に渡す → 0x13 を 0x0C に → 0x0C を書く。decode の結果も、2020.3.2 では使われません](figures/KL-UVM-028.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  typedef bit [63:0] uvm_reg_data_t;
  class uvm_reg_cbs;
    virtual function void encode(ref uvm_reg_data_t data[]); endfunction
    virtual function void decode(ref uvm_reg_data_t data[]); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class invert_cbs extends uvm_reg_cbs;
    function void encode(ref uvm_reg_data_t data[]);
      foreach (data[i]) data[i] = ~data[i];
    endfunction
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-028 --lang ja demo.sv
```

**11 行 19 列** に `KL-UVM-028` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| バックドアで書く値を変換する | Accellera 2020.3.2 では `encode` の結果が使われません。変換を独自のメソッドにして、`uvm_reg_backdoor` の書き込み処理から呼びます（対照例はメソッド名だけを変えています）。 |
| 規格どおりの変換に頼る | 使うライブラリが 18.11.2.7、18.11.2.8 のとおりに結果を引き継ぐか確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -8,7 +8,7 @@
 module demo;
   import uvm_pkg::*;
   class invert_cbs extends uvm_reg_cbs;
-    function void encode(ref uvm_reg_data_t data[]);
+    function void invert(ref uvm_reg_data_t data[]);
       foreach (data[i]) data[i] = ~data[i];
     endfunction
   endclass
```

## 検出範囲と根拠

`uvm_reg_cbs::encode` または `decode` を上書きしたメソッドを、宣言の位置に報告します。extern で宣言したメソッドも対象です。登録先や、実際に呼ばれるかは調べません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `class` | `"invert_cbs"` |
| `method` | `"encode"` |

IEEE 1800.2-2020 18.11.2.7、18.11.2.8 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-UVM-027](KL-UVM-027.md) · [索引](README.md) · [KL-UVM-029 →](KL-UVM-029.md)
