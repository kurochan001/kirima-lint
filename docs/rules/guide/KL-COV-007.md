# KL-COV-007　達成率から外す default ビン

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`tb` · `--check` · **助言**

`default` ビンは他のビンに当てはまらない値を記録します。サンプルがなくても、通常のビンがすべて達成されていれば、このカバーポイントの達成率は 100% になります。

![観測だけ → 15 を 1 回サンプル → full が達成 → 1 / 1 で 100%。2 つとも必須 → 15 を 1 回サンプル → other は未達 → 1 / 2 で 50%。この例では通常ビンの達成に 1 回のサンプルが必要です。ビンの宣言数と目標数を区別します。](figures/KL-COV-007.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [3:0] code);
  covergroup transfers;
    cp: coverpoint code {
      bins full = {15};
      bins other = default;
    }
  endgroup
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-007 --lang ja demo.sv
```

**5 行 20 列** に `KL-COV-007` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 残りの値を観測だけしたい | 既存のビンを維持します。集計側で達成率の分母・分子と未達目標の両方から除外します。 |
| 残りの値のどれかも必須 | 対照例は 0〜14 を 1 個の通常ビンにまとめます。必要な目標の数が変わります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   covergroup transfers;
     cp: coverpoint code {
       bins full = {15};
-      bins other = default;
+      bins other = {[0:14]};
     }
   endgroup
 endmodule
```

## 検出範囲と根拠

カバーポイントに宣言した通常の `bins ... = default` が対象です。`illegal_bins` や `default sequence` は除きます。集計スクリプトが実際に誤っているかは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `array` | `false` |
| `bin` | `"other"` |
| `coverpoint` | `"cp"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.5 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_coverage.cpp) · [回帰試験](../../../tests/test_template_coverage.py)

---

[← KL-COV-006](KL-COV-006.md) · [索引](README.md) · [KL-COV-008 →](KL-COV-008.md)
