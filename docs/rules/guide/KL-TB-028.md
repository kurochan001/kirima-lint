# KL-TB-028　同じオブジェクトを繰り返し送信

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

`mailbox` やキューに入るのはオブジェクトの複製ではなくハンドルです。ループの外で一度だけ `new` した `tr` を送り続けると、受け取り側が読む前に次の `randomize()` が値を上書きし、届いた項目がすべて同じ内容になるおそれがあります。

![1 個を再利用 → tr を 1 回 new → 4 回 put → 4 件とも同じ。毎回生成 → 毎回 new → 4 回 put → 4 件が独立。mailbox に入るのはハンドルです。中身は複製されません](figures/KL-TB-028.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class item;
    rand bit [7:0] data;
  endclass
  mailbox #(item) box = new();
  initial begin
    automatic item tr = new();
    repeat (4) begin
      if (!tr.randomize()) $fatal(1);
      box.put(tr);
    end
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-028 --lang ja demo.sv
```

**10 行 7 列** に `KL-TB-028` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 項目ごとに値を保持する | ループの先頭で `new` するか、送る直前に複製します。`randc` の巡回や前回値を使う制約は、オブジェクトを作り直すと引き継がれません。その場合は複製を送ります。 |
| 1 個を使い回す | 受け取り側が読み終えるまで次の更新を待ちます。時間制御や待ち合わせがあるループは指摘しません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,8 +4,9 @@
   endclass
   mailbox #(item) box = new();
   initial begin
-    automatic item tr = new();
+    automatic item tr;
     repeat (4) begin
+      tr = new();
       if (!tr.randomize()) $fatal(1);
       box.put(tr);
     end
```

## 検出範囲と根拠

同じプロセス内で `new` したハンドルを、後続のループが `randomize()` とともに `mailbox` の `put`・`try_put`、またはキューの `push_back`・`push_front` に渡す箇所を調べます。ループ内で生成・代入する場合、時間制御やタスク呼び出しがある場合、ハンドルをほかの関数に渡す場合、`break` や `return` で抜ける場合は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `container` | `"box"` |
| `handle` | `"tr"` |
| `method` | `"put"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8.12、15.4.3 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_loops.cpp) · [回帰試験](../../../tests/test_runtime_loops.py)

---

[← KL-TB-027](KL-TB-027.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
