# KL-SVA-004　assert final の動作から状態を更新

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **警告**

`assert final` の成功時と失敗時の処理は Postponed 領域で動きます。呼び出した関数がモジュール変数に書き込む場合も、その時刻の値を変更してしまいます。

![更新あり → assert final → record() → failures++。表示のみ → assert final → record() → ログ出力。診断は呼び出しを指し、関連位置から書き込み先をたどれます。](figures/KL-SVA-004.svg)

## 検出例

`demo.sv`

```systemverilog
module m(input logic valid);
  int failures = 0;
  function automatic void record();
    failures++;
  endfunction
  always @(valid) assert final (valid) else record();
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-004 --lang ja demo.sv
```

**6 行 45 列** に `KL-SVA-004` が 1 件（`warning`、終了値 `1`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 結果を記録する | 表示してログから集計します。カウンタの値が必要な処理は別に設計します。 |
| 同じ時刻に状態を更新する | 判定・記録する領域を見直します。`#0` への変更はサンプリングや実行の意味に影響します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module m(input logic valid);
   int failures = 0;
   function automatic void record();
-    failures++;
+    $display("failure");
   endfunction
   always @(valid) assert final (valid) else record();
 endmodule
```

## 検出範囲と根拠

直接呼ぶ関数やタスクの先頭から、分岐や遅延などに至るまでの代入・増減を追います。表示だけの処理、局所変数だけの更新、`assert #0`、多段呼び出しは対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `action` | `"fail"` |
| `region` | `"Postponed"` |
| `subroutine` | `"record"` |
| `variable` | `"failures"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.4、4.4.2.9 節 · [実装](../../../src/assertion_pitfalls.cpp) · [回帰試験](../../../tests/test_assertion_pitfalls.py)

---

[← KL-SVA-003](KL-SVA-003.md) · [索引](README.md) · [KL-SVA-005 →](KL-SVA-005.md)
