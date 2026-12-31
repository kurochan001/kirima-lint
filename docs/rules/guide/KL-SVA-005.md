# KL-SVA-005　前件を禁止する前提

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

この例では `assume` が毎回リセットを要求します。前件に必要な `rst_n` が成立しないため、後件の `b` を一度も検査せずに含意が成功します。

![リセット固定 → !rst_n を要求 → 前件が常に偽 → b の検査なし。解除を許す → rst_n が 1 → a が 1 なら発火 → 次の b を検査。含意の成功だけでは、前件が成立したかは分かりません。](figures/KL-SVA-005.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assume property (@(posedge clk) !rst_n);
  assert property (@(posedge clk) rst_n && a |=> b);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-005 --lang ja demo.sv
```

**3 行 35 列** に `KL-SVA-005` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 通常動作を検査する | リセット解除を許し、前件そのものもカバーします。対照例は全サンプルで解除を要求します。 |
| リセット中の挙動だけを調べる | 制約を保ち、リセット用の検査を別に定義します。通常時の性質は別の実行で確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assume property (@(posedge clk) !rst_n);
+  assume property (@(posedge clk) rst_n);
   assert property (@(posedge clk) rst_n && a |=> b);
 endmodule
```

## 検出範囲と根拠

同じモジュール直下、同じ明示クロックとエッジの単純な前提と前件を照合します。無効化条件、別のクロック、状態遷移をまたぐ推論は対象外です。シミュレーションでの `assume` の動作と区別してください。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `forbidden` | `["rst_n"]` |
| `implication` | `"\|=>"` |
| `target` | `"antecedent"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.12、16.14 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_constraints.cpp) · [回帰試験](../../../tests/test_sva_constraints.py)

---

[← KL-SVA-004](KL-SVA-004.md) · [索引](README.md) · [KL-SVA-006 →](KL-SVA-006.md)
