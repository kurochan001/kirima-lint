# KL-TB-041　値渡しの引数を待つタスク

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`input` 引数には、呼び出した時点の値が写ります。タスクの実行中に元の信号が変わっても引数は変わらないため、`@(posedge c)` はいつまでも終わりません。

![input で渡す → 値を写す → c は変わらない → 待ち続ける。ref で渡す → 信号を参照 → c が変わる → 3 回で終わる。タスクの中で変化を待つ信号は、値ではなく参照で渡します](figures/KL-TB-041.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  logic clk = 0;
  always #5 clk = ~clk;
  task automatic wait_cycles(input logic c, input int n);
    repeat (n) @(posedge c);
  endtask
  initial begin
    wait_cycles(clk, 3);
    $finish;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-041 --lang ja demo.sv
```

**5 行 18 列** に `KL-TB-041` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 呼び出し側の信号を待つ | automatic なタスクにして `ref` で渡すか、仮想インターフェースを渡します。 |
| 同じモジュールの決まった信号を待つ | 引数にせず、タスクの中で信号を直接参照します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo;
   logic clk = 0;
   always #5 clk = ~clk;
-  task automatic wait_cycles(input logic c, input int n);
+  task automatic wait_cycles(ref logic c, input int n);
     repeat (n) @(posedge c);
   endtask
   initial begin
```

## 検出範囲と根拠

タスクの `input` 引数だけを読む `@(…)` と `wait (…)` を調べます。タスク内で書き換える引数、ほかの信号や関数呼び出しも含む条件、クラスのハンドル、`event`、仮想インターフェースは除きます。引数ごとに最初の 1 件を報告します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `"c"` |
| `control` | `"event"` |
| `task` | `"wait_cycles"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 13.5.1、13.5.2 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_task.cpp) · [回帰試験](../../../tests/test_issues_task.py)

---

[← KL-TB-040](KL-TB-040.md) · [索引](README.md) · [KL-TB-042 →](KL-TB-042.md)
