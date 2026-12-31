# KL-UVM-016　レジスタのフロントドアに null を指定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`uvm_reg.set_frontdoor(null)` の結果は規格のこの節には明記されていません。Accellera UVM 2020.3.2 は null を参照し、Kirima UVM の修正モードは登録を解除します。

![Accellera 版 → null を指定 → ハンドル参照 → 実行が停止し得る。Kirima 修正版 → null を指定 → 登録を解除 → 標準の手順へ。レジスタとメモリで同じ処理になるとは限りません](figures/KL-UVM-016.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_reg_frontdoor; endclass
  class uvm_reg_map; endclass
  class uvm_reg;
    function void set_frontdoor(uvm_reg_frontdoor ftdr, uvm_reg_map map = null,
                                string fname = "", int lineno = 0);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_reg r = new;
  uvm_reg_frontdoor fd = new;
  initial r.set_frontdoor(null);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-016 --lang ja demo.sv
```

**14 行 27 列** に `KL-UVM-016` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 独自の手順を登録する | 生成した有効なハンドルを渡します。対照例はこちらの意図です。 |
| 標準の動作に戻す | そのライブラリで解除が可能かを確認します。登録が不要な構成では初めから登録しない方法もあります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -11,5 +11,5 @@
   import uvm_pkg::*;
   uvm_reg r = new;
   uvm_reg_frontdoor fd = new;
-  initial r.set_frontdoor(null);
+  initial r.set_frontdoor(fd);
 endmodule
```

## 検出範囲と根拠

`uvm_reg` のメソッドに直接 `null` を渡した場合です。`uvm_mem` や実行時に null になり得る変数は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argumentKind` | `"null"` |
| `class` | `"uvm_reg"` |
| `method` | `"set_frontdoor"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 18.4.5.2 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_adapter.cpp) · [回帰試験](../../../tests/test_kirima_adapter.py)

---

[← KL-UVM-015](KL-UVM-015.md) · [索引](README.md) · [KL-UVM-017 →](KL-UVM-017.md)
