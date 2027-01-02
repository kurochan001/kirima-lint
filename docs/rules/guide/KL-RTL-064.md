# KL-RTL-064　待っている間に見落とす入力の変化

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`rtl` · `--check` · **助言**

`always @*` は、本体の実行を終えてから次の変化を待ちます。`y = #5 a;` は `a` を先に読んで 5 単位時間待つため、その間に `a` が変わっても再計算は始まりません。`y` は古い値のまま残ります。

![ブロッキング → a を読む → 5 単位待つ → 変化を見落とす。ノンブロッキング → a を読む → 更新を予約 → 最後の値になる。待っている処理は、入力の変化で再び始まりません](figures/KL-RTL-064.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic a, output logic y);
  always @* y = #5 a;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-064 --lang ja demo.sv
```

**2 行 17 列** に `KL-RTL-064` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 入力の変化をすべて遅らせて伝える | ノンブロッキング代入 `y <= #5 a;` か、`assign #5 y = a;` を使います。連続代入では、5 単位時間より短いパルスは出力に現れません。 |
| 待っている間の変化を無視する | 意図したフィルタなら、その旨をコメントに残します。待った後に入力を読み直す記述なら、この規則は指摘しません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic a, output logic y);
-  always @* y = #5 a;
+  always @* y <= #5 a;
 endmodule
```

## 検出範囲と根拠

`always @*` と、エッジのない信号だけを並べた `always @(a or b)` を調べます。入力を読んだ後に `#`、`@`、`wait` で待つ処理が対象です。`#0`、エッジで始まる処理、先に待ってから読む `#5 y = a;`、待った後に同じ信号を読み直す処理、その処理自身が書き込む変数は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"assignment"` |
| `signal` | `"a"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、9.4.5 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rtl.cpp) · [回帰試験](../../../tests/test_issues_rtl.py)

---

[← KL-RTL-063](KL-RTL-063.md) · [索引](README.md) · [KL-RTL-065 →](KL-RTL-065.md)
