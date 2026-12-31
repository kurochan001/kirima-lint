# KL-UVM-011　簡易パターンと正規表現の記号

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

UVM の簡易パターンでは `*`、`+`、`?` 以外は通常の文字です。Accellera UVM 2020.3.2 は先頭の `^` を行頭として扱い、正規表現の DPI が有効な場合にはほかの記号も解釈します。

![記号として解釈 → ^top → 対象 top → 先頭が一致。文字として解釈 → ^top → 対象 top → 先頭の ^ がない。簡易パターンと正規表現のどちらを使うか明示します](figures/KL-UVM-011.svg)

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
  initial $display("%b", uvm_is_match("^top", "top"));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-011 --lang ja demo.sv
```

**8 行 39 列** に `KL-UVM-011` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| top という名前に一致させる | 簡易パターンを `top` と書きます。階層名が続く場合は別の指定が必要です。 |
| 正規表現の先頭指定を使う | 対応する環境で `/^top/` のように明示し、DPI が使えない環境では別途テストします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,5 +5,5 @@
 endpackage
 module demo;
   import uvm_pkg::*;
-  initial $display("%b", uvm_is_match("^top", "top"));
+  initial $display("%b", uvm_is_match("top", "top"));
 endmodule
```

## 検出範囲と根拠

`uvm_is_match` の第 1 引数か `uvm_config_db::set` の `inst_name` が定数で、`^`、`$`、縦線、波括弧、バックスラッシュを含む場合です。`/.../` と照合対象の文字列は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `"expr"` |
| `marker` | `"^"` |
| `method` | `"uvm_is_match"` |
| `notation` | `"glob"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 F.3.3.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_pattern.cpp) · [回帰試験](../../../tests/test_kirima_pattern.py)

---

[← KL-UVM-010](KL-UVM-010.md) · [索引](README.md) · [KL-UVM-012 →](KL-UVM-012.md)
