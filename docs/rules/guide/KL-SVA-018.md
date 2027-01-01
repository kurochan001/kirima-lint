# KL-SVA-018　1 サイクル応答の欠落と余分な応答の片側だけを検査

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`tb` · `--check` · **助言**

`d_req && d_gnt |=> d_valid` は受理した要求の応答漏れを検出します。要求を受理していないときは前件が成立しないため、次のサイクルに古い応答がもう一度出ても、この検査は失敗しません。

![応答が欠落 の場合は あり → 0 → response。余分な応答 の場合は なし → 1 → idle。応答が必ず 1 サイクル後に 1 回だけ返る契約を想定しています。](figures/KL-SVA-018.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, d_req, d_gnt, d_valid);
  response: assert property (@(posedge clk) disable iff (!rst_n)
                             d_req && d_gnt |=> d_valid);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-018 --lang ja demo.sv
```

**3 行 49 列** に `KL-SVA-018` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 固定 1 サイクルで応答する | 同じクロックと無効化条件の下で、受理がなければ次の valid が 0 であることも検査します。 |
| 応答までの時間が変わる | 未完了の要求を ID やキューで追跡し、対応する応答と照合します。この規則の対照例をそのまま適用できません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,4 +1,6 @@
 module demo(input logic clk, rst_n, d_req, d_gnt, d_valid);
   response: assert property (@(posedge clk) disable iff (!rst_n)
                              d_req && d_gnt |=> d_valid);
+  idle: assert property (@(posedge clk) disable iff (!rst_n)
+                         !(d_req && d_gnt) |=> !d_valid);
 endmodule
```

## 検出範囲と根拠

同じ接頭辞の `req`、`gnt`、`valid` を使う直接の `assert property` が対象です。`|=>` の受理側と未受理側を、信号、クロック、エッジ、単純な `disable iff` の極性まで照合します。`disable iff` を省いたプロパティには `default disable iff` の条件を使います。同値な別形式のプロパティ、手続き型モニタやスコアボードは網羅しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `grant` | `"d_gnt"` |
| `missingCheck` | `"idle"` |
| `request` | `"d_req"` |
| `response` | `"d_valid"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.12 節 · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_monitor.cpp) · [回帰試験](../../../tests/test_soc_monitor.py)

---

[← KL-SVA-017](KL-SVA-017.md) · [索引](README.md) · [KL-COV-001 →](KL-COV-001.md)
