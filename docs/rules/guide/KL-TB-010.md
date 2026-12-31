# KL-TB-010　静的初期化で取得するプロセス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **警告**

`initial` 内の宣言でも、静的変数の初期化はプロセスの開始に先行します。対象の実行中に自分のハンドルを取得するには、宣言と代入を分けます。

![宣言時 → 静的初期化 → self() を評価 → initial 開始。実行文 → 静的初期化 → initial 開始 → self() を評価。記述がブロック内にあっても、初期化時刻は変数の寿命で変わります。](figures/KL-TB-010.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  initial begin
    static std::process handle = std::process::self();
    $display("have handle %b", handle != null);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-010 --lang ja demo.sv
```

**3 行 34 列** に `KL-TB-010` が 1 件（`warning`、終了値 `1`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 起動した処理を追跡する | プロセス開始後に代入し、必要ならその直後に status を調べます。 |
| 複数の呼び出しを区別する | 同時呼び出しがある場合は、保存先自体も呼び出しごとに分けます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,7 @@
 module m;
   initial begin
-    static std::process handle = std::process::self();
+    std::process handle;
+    handle = std::process::self();
     $display("have handle %b", handle != null);
   end
 endmodule
```

## 検出範囲と根拠

組み込みの `std::process::self()` を静的初期値として直接呼ぶ場合が対象です。automatic 局所変数、同名のユーザー定義メソッド、実行文での代入は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `lifetime` | `"static"` |
| `method` | `"std::process::self"` |
| `variable` | `"handle"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.8、6.21、9.7 節 · [実装](../../../src/assertion_pitfalls.cpp) · [回帰試験](../../../tests/test_assertion_pitfalls.py)

---

[← KL-TB-009](KL-TB-009.md) · [索引](README.md) · [KL-TB-011 →](KL-TB-011.md)
