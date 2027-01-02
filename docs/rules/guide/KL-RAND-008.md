# KL-RAND-008　null を禁じてしまう && のガード

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

制約に書いた式は、真になることを求めます。`cfg != null && …` では「`cfg` が null でない」ことも条件に入るため、null のときは `randomize()` が失敗します。制約を外したいなら `if` を使います。

![&& でつなぐ → cfg が null → 式全体が偽 → 乱数生成に失敗。if で囲む → cfg が null → 制約を外す → 制約なしで生成。オブジェクトがあるときだけの制約は、if か -> で書きます](figures/KL-RAND-008.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class limits;
    bit [7:0] max = 16;
  endclass
  class packet;
    rand bit [7:0] size;
    limits cfg;
    constraint fit {
      cfg != null && size <= cfg.max;
    }
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-008 --lang ja demo.sv
```

**9 行 7 列** に `KL-RAND-008` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| オブジェクトがあるときだけ制約する | `if (cfg != null) …` か `cfg != null -> …` にします。 |
| オブジェクトが必ず要る | `randomize()` の前に null を調べ、専用のエラーを出します。失敗の理由がはっきりします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -6,7 +6,7 @@
     rand bit [7:0] size;
     limits cfg;
     constraint fit {
-      cfg != null && size <= cfg.max;
+      if (cfg != null) size <= cfg.max;
     }
   endclass
 endmodule
```

## 検出範囲と根拠

制約の文が `&&` でつながり、その一項がハンドルの null 検査で、別の項が同じハンドルのメンバーかメソッドを使う場合を調べます。`if`、`->`、`||` によるガード、`soft` 制約、メンバーを使わない null 検査は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `handle` | `"cfg"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18.5.12 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_rand.cpp) · [回帰試験](../../../tests/test_issues_rand.py)

---

[← KL-RAND-007](KL-RAND-007.md) · [索引](README.md) · [KL-RAND-009 →](KL-RAND-009.md)
