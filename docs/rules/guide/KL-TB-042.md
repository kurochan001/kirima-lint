# KL-TB-042　呼び出し側に届かない途中の出力

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`output` 引数の値は、タスクが終わるときに呼び出し側へ渡ります。`v` を 1 にしてから 0 に戻すと、渡るのは最後の 0 だけです。呼び出し側の信号にパルスは現れません。

![output で渡す → v = 1 → v = 0 で終了 → 0 だけが渡る。ref で渡す → v = 1 → v = 0 で終了 → パルスが出る。タスクの実行中に信号を動かすには、参照で渡します](figures/KL-TB-042.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  logic clk = 0, start = 0;
  always #5 clk = ~clk;
  task automatic pulse(output logic v);
    v = 1;
    @(posedge clk);
    v = 0;
  endtask
  initial pulse(start);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-042 --lang ja demo.sv
```

**5 行 5 列** に `KL-TB-042` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 実行中に信号を動かす | automatic なタスクにして `ref` で渡すか、仮想インターフェースを使います。モジュール内の信号なら、直接代入する方法もあります。 |
| 終了時の値だけを返す | 途中の代入を消すと、返す値がはっきりします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo;
   logic clk = 0, start = 0;
   always #5 clk = ~clk;
-  task automatic pulse(output logic v);
+  task automatic pulse(ref logic v);
     v = 1;
     @(posedge clk);
     v = 0;
```

## 検出範囲と根拠

`output` または `inout` 引数に書いた値を、時間が進んだ後に同じ文の並びで別の定数に置き換える場合を調べます。間でその引数を読む、`return` などで途中で終わる、時間が進まない、実行時に決まる値に置き換える場合は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `"v"` |
| `task` | `"pulse"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 13.5 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_task.cpp) · [回帰試験](../../../tests/test_issues_task.py)

---

[← KL-TB-041](KL-TB-041.md) · [索引](README.md) · [KL-TB-043 →](KL-TB-043.md)
