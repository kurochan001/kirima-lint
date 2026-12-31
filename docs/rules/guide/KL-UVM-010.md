# KL-UVM-010　設定項目名のパターン

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#kirima-uvm)　／　`tb` · `--check` · **助言**

`uvm_config_db::set` の第 3 引数はフィールド名です。Accellera UVM 2020.3.2 はこの名前を完全一致で検索します。Kirima UVM の修正モードはパターンも調べるため、同じ設定が届く範囲が変わります。

![完全一致 → 設定 limit* → 検索 limit3 → 名前が異なる。対象を明記 → 設定 limit3 → 検索 limit3 → 一致する。設定先の階層と設定項目の名前は別々に照合されます](figures/KL-UVM-010.svg)

## 検出例

この例の `uvm_pkg` は型とメソッドの解決を確認するための最小宣言です。実際の UVM ライブラリとは別に解析してください。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_component; endclass
  class uvm_config_db #(type T = int);
    static function void set(uvm_component cntxt, string inst_name, string field_name, T value);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  typedef uvm_config_db#(int) db;
  initial db::set(null, "env.agent", "limit*", 5);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-UVM-010 --lang ja demo.sv
```

**11 行 38 列** に `KL-UVM-010` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 特定の項目だけを設定する | 項目名を完全に書きます。複数あれば列挙します。 |
| 複数の項目をまとめて設定する | ライブラリの対応を確かめます。正規表現は DPI 設定も確認してください。新しい項目が増えると対象も増えます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -8,5 +8,5 @@
 module demo;
   import uvm_pkg::*;
   typedef uvm_config_db#(int) db;
-  initial db::set(null, "env.agent", "limit*", 5);
+  initial db::set(null, "env.agent", "limit3", 5);
 endmodule
```

## 検出範囲と根拠

定数の `field_name` に `*`、`?`、`+` またはスラッシュで囲んだ正規表現がある場合に示します。取得側の存在や実際の優先順位は判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `"field_name"` |
| `marker` | `"*"` |
| `method` | `"set"` |
| `notation` | `"glob"` |
| `package` | `"uvm_pkg"` |

IEEE 1800.2-2020 C.4.2.2.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#kirima-uvm) · [実装](../../../src/kirima_pattern.cpp) · [回帰試験](../../../tests/test_kirima_pattern.py)

---

[← KL-UVM-009](KL-UVM-009.md) · [索引](README.md) · [KL-UVM-011 →](KL-UVM-011.md)
