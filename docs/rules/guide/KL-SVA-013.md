# KL-SVA-013　現在値とサンプル値の混在

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

モジュールの並行アサーションで `const'(observed)` は評価時の現在値を参照します。通常の `expected` はサンプル値です。同じタイムスロットの更新が片側だけに反映されることがあります。

![現在値を比較 → サンプル時 0 → 評価までに 1 → 左辺は 1。サンプル値を比較 → サンプル時 0 → 評価までに 1 → 左辺は 0。同じ時刻に更新があると観測する値が分かれます](figures/KL-SVA-013.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [7:0] expected, observed);
  check_data: assert property (@(posedge clk) const'(observed) == expected);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-013 --lang ja demo.sv
```

**2 行 47 列** に `KL-SVA-013` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じサンプルを比較する | キャストを外します。当該時刻での更新は次のサンプルに反映されます。 |
| 更新後と更新前を比較する | 意図を明記して残します。代入がどの領域で実行されるかも確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, input logic [7:0] expected, observed);
-  check_data: assert property (@(posedge clk) const'(observed) == expected);
+  check_data: assert property (@(posedge clk) observed == expected);
 endmodule
```

## 検出範囲と根拠

明示したクロックで、変数への `const'` と通常の信号を直接比較する式や、`$sampled`・`$past` の第 1 引数の同様のキャストを調べます。手続き内のアサーションと無効化条件は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `context` | `"comparison"` |
| `currentSignal` | `"observed"` |
| `sampledSignal` | `"expected"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.5.1 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_sva.cpp) · [回帰試験](../../../tests/test_series_sva.py)

---

[← KL-SVA-012](KL-SVA-012.md) · [索引](README.md) · [KL-SVA-014 →](KL-SVA-014.md)
