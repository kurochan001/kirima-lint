# KL-COV-008　重み 0 のカバーポイントとクロス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`tb` · `--check` · **助言**

`option.weight = 0` を指定した項目は、インスタンスの達成率を集計するときに寄与しません。サンプルやビンの記録は続くので、個別の結果を参照する用途に使えます。

![重み 0 → 項目の達成率 0% → 別の項目は 100% → 全体は 100%。重み 1 → 項目の達成率 0% → 別の項目は 100% → 全体は 50%。図では重み 1 の項目がもう一つあると仮定しています。単独項目の達成率は同じです。](figures/KL-COV-008.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [3:0] code);
  covergroup transfers;
    cp: coverpoint code {
      option.weight = 0;
      bins full = {15};
    }
  endgroup
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-008 --lang ja demo.sv
```

**4 行 23 列** に `KL-COV-008` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 単独の観測やクロスの軸として使う | 重みを 0 のままにし、単独の達成を別途要求するか決めます。 |
| グループ達成率に反映する | 対照例では重みを 1 にします。ほかの項目の重みと合わせて期待値を計算します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo(input logic [3:0] code);
   covergroup transfers;
     cp: coverpoint code {
-      option.weight = 0;
+      option.weight = 1;
       bins full = {15};
     }
   endgroup
```

## 検出範囲と根拠

カバーポイントまたはクロスの宣言内で、`option.weight` に定数 0 を設定した箇所を調べます。型の設定、カバーグループ自身の設定、実行時の再代入は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `kind` | `"coverpoint"` |
| `name` | `"cp"` |
| `weight` | `0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.7 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_coverage.cpp) · [回帰試験](../../../tests/test_template_coverage.py)

---

[← KL-COV-007](KL-COV-007.md) · [索引](README.md) · [KL-COV-009 →](KL-COV-009.md)
