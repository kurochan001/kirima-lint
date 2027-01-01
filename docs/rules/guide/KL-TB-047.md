# KL-TB-047　$finish がなく終わらないシミュレーション

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

`$finish` を呼ばないシミュレーションは、予定されたイベントがなくなった時点で終わります。クロックを作り続ける処理があるとイベントが尽きず、検査が終わった後も実行が続きます。

![終了の指示なし → done を表示 → クロックが続く → 終わらない。$finish あり → done を表示 → $finish → 時刻 35 で終了。時間切れで止まると、合格した試験も失敗として数えられます](figures/KL-TB-047.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  bit clk;
  always #5 clk = ~clk;
  initial begin
    repeat (4) @(posedge clk);
    $display("done");
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-047 --lang ja demo.sv
```

**3 行 10 列** に `KL-TB-047` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 試験の完了で終わる | 最後の検査の後に `$finish` を呼びます。 |
| 異常時も必ず終わる | 完了を待つ処理とは別に、上限時刻で `$fatal` を呼ぶ処理を加えます。 |
| クロックだけを止める | `repeat` で回数を決めるか、`forever` を `disable` で終わらせます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,5 +4,6 @@
   initial begin
     repeat (4) @(posedge clk);
     $display("done");
+    $finish;
   end
 endmodule
```

## 検出範囲と根拠

遅延だけで進む `always` または `forever` があり、解析したソースのどこにも `$finish`、`$stop`、`$fatal`、`$exit`、`run_test`、`program` がない場合に、最初の 1 か所を指摘します。

呼び出しに到達できるかは調べません。失敗時だけの `$fatal` があっても指摘しないため、正常終了の経路は別に確認してください。ループの中で信号やタスクを待つ処理、`break` や `return` がある `forever`、ソースに `disable` がある場合の `forever` も除きます。UVM はライブラリ自体が `$finish` を呼ぶため、対象になりません。

元の事例は kirimasim-tests の [#4](https://github.com/kurochan001/kirimasim-tests/issues/4)、[#90](https://github.com/kurochan001/kirimasim-tests/issues/90) です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `process` | `"always"` |
| `signal` | `"clk"` |
| `termination` | `"none"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.4、20.2 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_run.cpp) · [回帰試験](../../../tests/test_suite_run.py)

---

[← KL-TB-040](KL-TB-040.md) · [索引](README.md) · [KL-TB-048 →](KL-TB-048.md)
