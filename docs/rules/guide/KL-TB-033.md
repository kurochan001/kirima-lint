# KL-TB-033　実行のたびには評価されない静的変数の初期値

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`always` の中に書いた `static` 変数の初期化は、時刻 0 より前に一度だけ行われます。クロックのたびに `data` を取り込む処理には見えますが、`seen` は最初の値から変わりません。

![static → 開始前に評価 → data = a1, b2 → seen は変化なし。automatic → 毎回評価 → data = a1, b2 → seen = a1, b2。static 変数の初期化は、initial と always の開始前に終わります](figures/KL-TB-033.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [7:0] data);
  always @(posedge clk) begin
    static logic [7:0] seen = data;
    $display("%h", seen);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-033 --lang ja demo.sv
```

**3 行 31 列** に `KL-TB-033` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 実行のたびに値を取り込む | `automatic` を付けます。宣言と代入文を分けても同じ結果になります。 |
| 前回の値を保持する | `static` は残し、初期値を定数にします。更新は別の代入文で書きます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, input logic [7:0] data);
   always @(posedge clk) begin
-    static logic [7:0] seen = data;
+    automatic logic [7:0] seen = data;
     $display("%h", seen);
   end
 endmodule
```

## 検出範囲と根拠

`initial`、`always`、タスク、関数の中にある静的変数の初期値を調べます。変数やネットの値、引数、`$time` などを読む場合が対象です。定数、`const` 変数、パラメータ、`$bits` や `$size` による型の参照は除きます。モジュール直下の変数は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `lifetime` | `"static"` |
| `source` | `"data"` |
| `variable` | `"seen"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.21、10.5 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_static.cpp) · [回帰試験](../../../tests/test_semantics_static.py)

---

[← KL-TB-032](KL-TB-032.md) · [索引](README.md) · [KL-TB-034 →](KL-TB-034.md)
