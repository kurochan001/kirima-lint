# KL-TB-038　終わらない子プロセスを待つ wait fork

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`wait fork` は、そのプロセスが起動した**すべての**子プロセスの終了を待ちます。クロックを監視する `forever` は終わらないため、100 単位時間の刺激が済んでも `done` には進みません。

![まとめて待つ → 監視と刺激 → wait fork → 先に進まない。刺激だけを待つ → 監視を起動 → 刺激を join → done に到達。監視処理は動かしたまま、終わりのある処理だけを待ちます](figures/KL-TB-038.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk);
  initial begin
    fork
      forever @(posedge clk) $display("%0t", $time);
      #100;
    join_none
    wait fork;
    $display("done");
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-038 --lang ja demo.sv
```

**7 行 5 列** に `KL-TB-038` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 刺激の終了を待つ | 刺激だけを `fork…join` に入れます。監視処理は別の `join_none` で起動します。 |
| 監視も含めて終わらせる | 監視のループに終了条件を付けるか、刺激の完了後に `disable fork` で止めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,9 +2,10 @@
   initial begin
     fork
       forever @(posedge clk) $display("%0t", $time);
+    join_none
+    fork
       #100;
-    join_none
-    wait fork;
+    join
     $display("done");
   end
 endmodule
```

## 検出範囲と根拠

`join_none` または `join_any` で起動した子プロセスに、抜け出せない `forever` があり、後続の `wait fork` の先にまだ文がある場合を調べます。子から呼ぶタスクの中も追います。`break`、`return`、`$finish` などで終わるループ、`disable` や `kill` を含むプロセス、`wait fork` が最後の文である形は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `loop` | `"forever"` |
| `waits` | `"all immediate children"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.6.1 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_time.cpp) · [回帰試験](../../../tests/test_semantics_time.py)

---

[← KL-TB-037](KL-TB-037.md) · [索引](README.md) · [KL-TB-039 →](KL-TB-039.md)
