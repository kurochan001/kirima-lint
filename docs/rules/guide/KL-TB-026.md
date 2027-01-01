# KL-TB-026　foreach の走査中に要素数を変更

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

`foreach` で回っている配列に `delete` や `push_back` を行うと、IEEE 1800-2023 では以降の走査結果が未定義です。次の要素を飛ばしたり、無効な添字を読んだりするおそれがあります。

![走査中に削除 → 3, 0, 0, 5 → q.delete(1) → 結果は未定義。先に抽出 → 3, 0, 0, 5 → 0 以外を find → 3, 5 が残る。要素を取り除く処理を走査と分けます](figures/KL-TB-026.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int q[$] = '{3, 0, 0, 5};
  initial begin
    foreach (q[i])
      if (q[i] == 0) q.delete(i);
    $display("%0d", q.size());
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-026 --lang ja demo.sv
```

**5 行 22 列** に `KL-TB-026` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 条件に合う要素をすべて除く | `find` で残す要素を選ぶか、添字の大きい側から `for` で削除します。連想配列ではキーを別のキューに集め、走査後に削除します。 |
| 最初の 1 件だけ除く | 削除の直後に `break` または `return` で抜けます。この形は指摘しません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,8 +1,7 @@
 module demo;
   int q[$] = '{3, 0, 0, 5};
   initial begin
-    foreach (q[i])
-      if (q[i] == 0) q.delete(i);
+    q = q.find(x) with (x != 0);
     $display("%0d", q.size());
   end
 endmodule
```

## 検出範囲と根拠

`foreach` の本体で、走査中の配列自身に `delete`、`insert`、`push_back`、`push_front`、`pop_back`、`pop_front` を直接呼ぶ箇所を調べます。呼び出しの後に `break`、`return`、`disable` がある場合、別の配列や `q[i].delete()` のような要素側の操作、`fork` で起動した処理は除外します。呼び出し先のタスクや関数の中、配列全体への代入は追いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `"q"` |
| `method` | `"delete"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.7.3 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_loops.cpp) · [回帰試験](../../../tests/test_runtime_loops.py)

---

[← KL-TB-025](KL-TB-025.md) · [索引](README.md) · [KL-TB-027 →](KL-TB-027.md)
