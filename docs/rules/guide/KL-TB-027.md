# KL-TB-027　disable fork が監視処理まで停止

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

`disable fork` は、呼び出したプロセスから起動した子孫のうち実行中のものをすべて止めます。待ち合わせのタイムアウトだけを止めるつもりでも、先に `join_none` で起動した監視処理まで止まり、以降の異常を見逃すおそれがあります。

![範囲が広い → watch を起動 → disable fork → watch も停止。範囲を限定 → fork で囲む → disable fork → watch は継続。disable fork は呼び出したプロセスの子孫だけに作用します](figures/KL-TB-027.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, done);
  task automatic watch;
    forever @(posedge clk)
      if ($isunknown(done)) $error("done is unknown");
  endtask
  initial begin
    fork
      watch();
    join_none
    fork
      wait (done);
      #100 $error("timeout");
    join_any
    disable fork;
    repeat (10) @(posedge clk);
    $finish;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-027 --lang ja demo.sv
```

**14 行 5 列** に `KL-TB-027` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 待ち合わせだけを打ち切る | `fork begin … end join` で囲み、その内側で `disable fork` を実行します。監視処理は別のプロセスの子なので止まりません。 |
| 監視処理も含めて終える | 現状の記述で目的を満たします。以降に監視が必要な期間がないことを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -7,11 +7,13 @@
     fork
       watch();
     join_none
-    fork
-      wait (done);
-      #100 $error("timeout");
-    join_any
-    disable fork;
+    fork begin
+      fork
+        wait (done);
+        #100 $error("timeout");
+      join_any
+      disable fork;
+    end join
     repeat (10) @(posedge clk);
     $finish;
   end
```

## 検出範囲と根拠

1 つのプロセス内で `join_none`、`join_any`、`disable fork` がこの順に並ぶ箇所を調べます。間に `wait fork` や別の `disable fork` がある場合と、直後に `$finish`、`$fatal`、`$stop` で終える場合は除外します。呼び出し先のタスクが起動したプロセスと、監視処理がすでに終わっているかどうかは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `background` | `"join_none"` |
| `race` | `"join_any"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.3.2、9.6.3 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_fork.cpp) · [回帰試験](../../../tests/test_runtime_fork.py)

---

[← KL-TB-026](KL-TB-026.md) · [索引](README.md) · [KL-TB-028 →](KL-TB-028.md)
