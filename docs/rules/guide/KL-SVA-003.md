# KL-SVA-003　onehot 検査を通過する X/Z

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

`$onehot` は 1 がちょうど一つ、`$onehot0` は一つ以下なら真です。X/Z は 1 の個数に含まれません。

![個数だけ → 4'b01x0 → 1 が一つ → 成立。未知値も検査 → 4'b01x0 → X がある → 不成立。例は演算子の性質を示します。実際にその値を取るかは別途確認します。](figures/KL-SVA-003.svg)

## 検出例

`demo.sv`

```systemverilog
module m(input logic clk, input logic [3:0] grant);
  assert property (@(posedge clk) $onehot(grant));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-003 --lang ja demo.sv
```

**2 行 35 列** に `KL-SVA-003` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| X/Z も異常とする | 同じサンプルの信号に `!$isunknown(grant)` を併用します。 |
| 既知の 1 だけを数える | 未知値を許す期間と、別の検査で禁止する期間を区別します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module m(input logic clk, input logic [3:0] grant);
-  assert property (@(posedge clk) $onehot(grant));
+  assert property (@(posedge clk) !$isunknown(grant) && $onehot(grant));
 endmodule
```

## 検出範囲と根拠

即時 assert または明示クロックの単純な assert property で 4 値の信号名を検査します。2 値、表示、含意、1 ビットの `$onehot` を除きます。別信号や一部分だけのガードは全体を保護しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `assertion` | `"concurrent"` |
| `example` | `{"result": true, "value": "4'b01x0"}` |
| `fourState` | `true` |
| `function` | `"$onehot"` |
| `signal` | `"grant"` |
| `width` | `4` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 20.9 節 · [実装](../../../src/assertion_pitfalls.cpp) · [回帰試験](../../../tests/test_assertion_pitfalls.py)

---

[← KL-SVA-002](KL-SVA-002.md) · [索引](README.md) · [KL-SVA-004 →](KL-SVA-004.md)
