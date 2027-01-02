# KL-COV-013　除外で空になり、集計から消えるビン

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`ignore_bins` の値は、ほかのビンからも除かれます。`low` の 1 から 4 がすべて除外の範囲に入ると、ビンは空になり、集計の対象から外れます。未達のビンとしては残らないため、測っていないのに 100% に届きます。

![0〜4 を除外 → low は 1〜4 → 値が残らない → 集計から消える。0 だけを除外 → low は 1〜4 → 値が残る → 未達が見える。除外の範囲が、測りたい値と重なっていないか確かめます](figures/KL-COV-013.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [3:0] len);
  covergroup lengths @(posedge clk);
    size: coverpoint len {
      bins low = {[1:4]};
      bins high = {[5:15]};
      ignore_bins reserved = {[0:4]};
    }
  endgroup
  lengths cg = new;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-013 --lang ja demo.sv
```

**4 行 12 列** に `KL-COV-013` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 一部の値だけを除く | 除外の範囲を狭め、測りたいビンに値を残します。 |
| ビン全体が不要 | ビンの定義を消すと、測る対象がはっきりします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,7 +3,7 @@
     size: coverpoint len {
       bins low = {[1:4]};
       bins high = {[5:15]};
-      ignore_bins reserved = {[0:4]};
+      ignore_bins reserved = {0};
     }
   endgroup
   lengths cg = new;
```

## 検出範囲と根拠

値のビンは、すべての値が `ignore_bins` か `illegal_bins` に含まれる場合に報告します。遷移のビンは、すべての系列が除外された系列を含む場合に報告します。除外側に `iff` や `with` がある場合、`wildcard`、`default`、集合の式、実行時に決まる値は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bin` | `"low"` |
| `excludedBy` | `["reserved"]` |
| `kind` | `"value"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.5.5、19.5.6 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_cov.cpp) · [回帰試験](../../../tests/test_issues_cov.py)

---

[← KL-COV-012](KL-COV-012.md) · [索引](README.md) · [KL-AMS-001 →](KL-AMS-001.md)
