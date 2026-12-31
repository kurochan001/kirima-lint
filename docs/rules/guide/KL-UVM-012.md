# KL-UVM-012　DPI 無効時のプラス記号

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

簡易パターンの `+` は 1 文字以上を表します。Accellera UVM 2020.3.2 の `UVM_NO_DPI` または `UVM_REGEX_NO_DPI` 構成では文字 `+` 自体に一致します。Kirima UVM の修正では `?*` に展開します。

![DPI 無効の旧版 → t+p → 対象 top → + と o が異なる。簡易パターン → t?*p → ? が o、* は空 → 一致する。任意の 1 文字と 0 文字以上の組み合わせです](figures/KL-UVM-012.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  function automatic bit uvm_is_match(string expr, string str);
    return expr == str;
  endfunction
endpackage
module demo;
  import uvm_pkg::*;
  initial $display("%b", uvm_is_match("t+p", "top"));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-012 --lang ja demo.sv
```

**8 行 39 列** に `KL-UVM-012` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 1 文字以上を許す | `?*` なら必須の 1 文字と任意の続きになります。 |
| プラスそのものを比較する | 固定の文字列なら文字列同士を比較します。ほかのワイルドカードも働かなくなります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,5 +5,5 @@
 endpackage
 module demo;
   import uvm_pkg::*;
-  initial $display("%b", uvm_is_match("t+p", "top"));
+  initial $display("%b", uvm_is_match("t?*p", "top"));
 endmodule
```

## 検出範囲と根拠

`uvm_is_match` のパターンか `uvm_config_db::set` のインスタンス名に定数の `+` があれば示します。`/.../` は対象外です。実行時のライブラリ設定は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `"expr"` |
| `marker` | `"+"` |
| `method` | `"uvm_is_match"` |
| `notation` | `"glob"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 F.3.3.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_pattern.cpp) · [回帰試験](../../../tests/test_kirima_pattern.py)

---

[← KL-UVM-011](KL-UVM-011.md) · [索引](README.md) · [KL-UVM-013 →](KL-UVM-013.md)
