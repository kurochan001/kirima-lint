# KL-RTL-034　case 項目の値で決まる分岐

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

`q` が 2 の項目では下位ビットが 0 に決まります。その直後の `if (q[0])` で真側を試そうとしても、この項目の中では通りません。

![現在の条件 → q が 2 → q[0] は 0 → 偽側だけ通る。独立した入力 → q が 2 → en は 0 または 1 → 両側が候補。項目を選ぶ値と、その中で調べるビットを対応させます。](figures/KL-RTL-034.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, input logic [1:0] q, output logic hit);
  always_ff @(posedge clk) case (q)
    2'd2: if (q[0]) hit <= 1'b1; else hit <= 1'b0;
    default: hit <= 1'b0;
  endcase
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-034 --lang ja demo.sv
```

**3 行 15 列** に `KL-RTL-034` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 別の入力で遷移先を選ぶ | 対照例では `en` が分岐を決めます。本来の遷移条件を仕様書で確認します。 |
| この項目の遷移先は一つ | 分岐の必要性を確認し、意図した遷移と実装を照合します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, en, input logic [1:0] q, output logic hit);
   always_ff @(posedge clk) case (q)
-    2'd2: if (q[0]) hit <= 1'b1; else hit <= 1'b0;
+    2'd2: if (en) hit <= 1'b1; else hit <= 1'b0;
     default: hit <= 1'b0;
   endcase
 endmodule
```

## 検出範囲と根拠

単一の定数ラベルと、直下の `if` で調べる同一信号のビットまたはその論理否定を照合します。宣言の添字方向を考慮し、複数ラベルや途中に代入が入る場合は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bitValue` | `0` |
| `index` | `0` |
| `itemValue` | `2` |
| `selector` | `"q"` |
| `unreachableBranch` | `"true"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.4、12.5 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_case.cpp) · [回帰試験](../../../tests/test_unr_case.py)

---

[← KL-RTL-033](KL-RTL-033.md) · [索引](README.md) · [KL-RTL-035 →](KL-RTL-035.md)
