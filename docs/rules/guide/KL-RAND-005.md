# KL-RAND-005　符号付き乱数の剰余が負になる

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

`$random` は符号付き 32 ビットの値を返します。剰余の符号は左辺に従うため、`$random % 10` は 0〜9 ではなく -9〜9 です。添字や待ち時間に使うと範囲を外れます。

![符号付き → $random → -7 % 10 → -7。符号なし → $urandom_range → 上限 9 → 0〜9。図の -7 は値の一例です](figures/KL-RAND-005.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int index;
  initial begin
    index = $random % 10;
    $display("%0d", index);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-005 --lang ja demo.sv
```

**4 行 13 列** に `KL-RAND-005` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 0 以上の値が必要 | `$urandom_range(9)` または `$urandom % 10` を使います。どちらも符号なしなので、`int` に代入するときは `int'(...)` で変換を明示します。乱数の系列が変わるため、同じシードでも以前の刺激は再現しません。`{$random} % 10` なら `$random` の系列を保てます。 |
| 負の値も使う | `$urandom_range` では表せない範囲です。受け取る変数が符号付きで、-9〜9 を想定していることを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo;
   int index;
   initial begin
-    index = $random % 10;
+    index = int'($urandom_range(9));
     $display("%0d", index);
   end
 endmodule
```

## 検出範囲と根拠

`$random` を直接の左辺とする符号付きの `%` を調べます。`$urandom`、`{$random}` や `$unsigned` による符号なし化、符号なしの除数は除外します。除数が 2 のべき乗で、結果をちょうどその範囲のビット幅に切り詰める `3'($random % 8)` も 0〜7 になるため除外します。変数に代入してから計算する式は追いません。除数が定数でなければ、`divisor`、`minimum`、`maximum` は出力しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `divisor` | `10` |
| `function` | `"$random"` |
| `maximum` | `9` |
| `minimum` | `-9` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.3、11.8.1、20.14 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_random.cpp) · [回帰試験](../../../tests/test_runtime_random.py)

---

[← KL-RAND-004](KL-RAND-004.md) · [索引](README.md) · [KL-RAND-006 →](KL-RAND-006.md)
