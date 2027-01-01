# KL-RAND-010　上限のない動的配列のサイズ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`data.size() > 0` は下限だけを決めます。上限がなければ、ソルバーは非常に大きなサイズも選べます。メモリを使い切る、時間がかかる、ツールの上限でエラーになるなど、結果はツールによって変わります。

![下限だけ → size > 0 → 上限なし → 巨大な配列も可。範囲を指定 → 1 から 16 → 上限は 16 → 必要な大きさ。サイズの制約には、下限と上限の両方を書きます](figures/KL-RAND-010.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class packet;
    rand byte data[];
    constraint filled {
      data.size() > 0;
    }
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-010 --lang ja demo.sv
```

**5 行 7 列** に `KL-RAND-010` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 決まった範囲の長さを作る | `inside {[1:16]}` のように、下限と上限を一緒に書きます。 |
| テストごとに上限を変える | 上限を変数にして、既定値を持つ制約をクラスに置きます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   class packet;
     rand byte data[];
     constraint filled {
-      data.size() > 0;
+      data.size() inside {[1:16]};
     }
   endclass
 endmodule
```

## 検出範囲と根拠

`rand` の動的配列かキューについて、クラスと基底クラスの制約に `size()` の下限か `!=` だけがある場合を調べます。等号、`inside`、上限、サイズを使うほかの式がある配列と、最大長を宣言したキューは除きます。派生クラスや `randomize() with` で加える上限は分かりません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `"data"` |
| `bound` | `"data.size() > 0"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18.4 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rand.cpp) · [回帰試験](../../../tests/test_issues_rand.py)

---

[← KL-RAND-009](KL-RAND-009.md) · [索引](README.md) · [KL-UVM-001 →](KL-UVM-001.md)
