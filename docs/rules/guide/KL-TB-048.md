# KL-TB-048　時間を進めずに続けた変更の見逃し

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

一つの処理が遅延や待機を挟まずに信号を 2 回変えると、その間に別の処理が動く保証はありません。待っている処理が動いたときには、先の値は残っていない場合があります。

![続けて変更 → start = 1 → すぐに start = 0 → 見逃す場合がある。時間を空ける → start = 1 → #1 の間は 1 → started を表示。規格は処理の間の実行順を決めていないため、ツールによって結果が変わります](figures/KL-TB-048.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  logic start = 0;
  initial begin
    wait (start);
    $display("started");
  end
  initial begin
    #10 start = 1;
    start = 0;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-048 --lang ja demo.sv
```

**9 行 5 列** に `KL-TB-048` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 相手に値を伝える | 遅延かクロックのエッジまで値を保ちます。 |
| 一瞬の出来事を伝える | `event` を使い、`wait (ev.triggered)` で待ちます。同じ時刻の間は成立したままです。 |
| 回数を数える | イベントごとに時刻を分けるか、キューや `mailbox` に 1 件ずつ入れます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -6,6 +6,6 @@
   end
   initial begin
     #10 start = 1;
-    start = 0;
+    #1 start = 0;
   end
 endmodule
```

## 検出範囲と根拠

同じ処理の中で時間を進めずに続くブロッキング代入と、同じモジュールで同じ信号を待つ別の処理を組み合わせて調べます。

| `form` | 待つ側 | 続けた変更 |
|---|---|---|
| `level` | 一つの信号だけを調べる `wait (…)` | 条件を成立させる定数を入れた後、成立しない定数を入れる |
| `repeat` | `repeat (n) @(…)` | 待っているイベントが 2 回起きる |
| `edge` | `@(…)` | 同じ信号で、待っているエッジが 2 回起きる |

`#0` を含む遅延、待機、ノンブロッキング代入、タスクや関数の呼び出しが間にある形は除きます。回数を数えない `always @(v)`、実行時に決まる値の `level`、階層名での待機も対象外です。

掲載例では、kirimasim 0.7.5 は `started` を表示し、Icarus Verilog 13.0 と Verilator 5.054 は表示しませんでした。どちらも規格で許される実行順です。

元の事例は kirimasim-tests の [#109](https://github.com/kurochan001/kirimasim-tests/issues/109) です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `earlier` | `"start"` |
| `form` | `"level"` |
| `signal` | `"start"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.6、9.4.2、9.4.3 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_run.cpp) · [回帰試験](../../../tests/test_suite_run.py)

---

[← KL-TB-047](KL-TB-047.md) · [索引](README.md) · [KL-TB-049 →](KL-TB-049.md)
