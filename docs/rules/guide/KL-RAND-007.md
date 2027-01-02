# KL-RAND-007　端の要素で配列の外を読む foreach 制約

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`foreach` は最後の要素でも制約を作ります。`i` が 3 のとき、`addr[i + 1]` は 4 要素の配列の外を指します。この制約が自動で外れることはなく、`randomize()` は失敗します。

![条件なし → i = 3 → addr[4] を読む → 乱数生成に失敗。if で除く → i = 3 → 制約を作らない → 昇順に生成。隣の要素と比べる制約では、端の要素を条件で除きます](figures/KL-RAND-007.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class burst;
    rand bit [7:0] addr[4];
    constraint rising {
      foreach (addr[i]) addr[i] < addr[i + 1];
    }
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-007 --lang ja demo.sv
```

**5 行 35 列** に `KL-RAND-007` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 隣り合う要素を順に比べる | `if (i < addr.size() - 1)` や `i > 0 ->` のように、ループ変数の条件で端を除きます。 |
| 末尾から先頭へ一巡させる | `addr[(i + 1) % 4]` のように、添字が範囲に収まる式を書きます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   class burst;
     rand bit [7:0] addr[4];
     constraint rising {
-      foreach (addr[i]) addr[i] < addr[i + 1];
+      foreach (addr[i]) if (i < 3) addr[i] < addr[i + 1];
     }
   endclass
 endmodule
```

## 検出範囲と根拠

`foreach` 制約の中で、走査中の配列を「ループ変数 ± 定数」の添字で読む場合を調べます。`randomize() with` の中も対象です。ループ変数を使う `if`、`->`、`||`、`? :` の中、剰余などの別の式、走査していない配列、連想配列は除きます。条件の範囲が正しいかどうかは確かめません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `"addr"` |
| `index` | `"i + 1"` |
| `loopVariable` | `"i"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18.5.7.1、18.5.12 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rand.cpp) · [回帰試験](../../../tests/test_issues_rand.py)

---

[← KL-RAND-006](KL-RAND-006.md) · [索引](README.md) · [KL-RAND-008 →](KL-RAND-008.md)
