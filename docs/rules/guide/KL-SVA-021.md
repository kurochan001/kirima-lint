# KL-SVA-021　上限のない応答待ちでは失敗が報告されない

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`##[1:$]` は、いつまで待っても「次のサイクルで応答が来るかもしれない」状態のままです。`assert property` ではこの列が弱い評価になり、`ack` が一度も来なくても失敗は報告されません。

![##[1:$] → req = 1 → ack が来ない → 失敗の報告なし。##[1:8] → req = 1 → ack が来ない → 8 サイクルで失敗。上限を決めると、応答がないことを有限の時間で判定できます](figures/KL-SVA-021.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, req, ack);
  answered: assert property (@(posedge clk) req |-> ##[1:$] ack);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-021 --lang ja demo.sv
```

**2 行 53 列** に `KL-SVA-021` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 応答の期限を検査する | `##[1:8]` のように、仕様で決まる上限を書きます。期限を過ぎた時点で失敗が報告されます。 |
| 期限はないが応答は必須 | `strong(##[1:$] ack)` とします。終了時に未完了の要求をどう報告するかは、使うツールで確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, req, ack);
-  answered: assert property (@(posedge clk) req |-> ##[1:$] ack);
+  answered: assert property (@(posedge clk) req |-> ##[1:8] ack);
 endmodule
```

## 検出範囲と根拠

`assert property` の後件、または含意のないプロパティを調べます。上限のない `##[m:$]`、`##[*]`、`##[+]` と、列の最後にある `[->n]`、`[=n]` が対象です。名前付きのシーケンスとプロパティの中も追います。`strong`、明示した `weak`、`assume`、`cover`、`restrict`、`throughout` などで途中に失敗できる列は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `operator` | `"##[1:$]"` |
| `position` | `"consequent"` |
| `strength` | `"weak"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.12.2 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_sva.cpp) · [回帰試験](../../../tests/test_semantics_sva.py)

---

[← KL-SVA-020](KL-SVA-020.md) · [索引](README.md) · [KL-COV-001 →](KL-COV-001.md)
