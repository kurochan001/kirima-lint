# KL-TB-040　クロックのエッジ直後に読むクロッキング変数

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`cb.data` は、クロックのエッジと同じ時刻に新しいサンプル値へ更新されます。`@(posedge clk)` で再開した処理は、その更新と競合します。前のサイクルの値を読むことがあります。

![エッジを待つ → a1 の次が b2 → 更新と競合 → a1 か b2。@(cb) を待つ → a1 の次が b2 → 更新を待つ → b2。@(cb) は、サンプル値の更新が終わった後に起きます](figures/KL-TB-040.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [7:0] data);
  clocking cb @(posedge clk);
    input data;
  endclocking
  always @(posedge clk) $display("%h", cb.data);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-040 --lang ja demo.sv
```

**5 行 40 列** に `KL-TB-040` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 今回のサンプル値を読む | `@(cb)` を待ちます。インターフェース経由なら `@(vif.cb)` です。 |
| 前回のサンプル値を使う | `@(cb)` で値を変数へ保存し、次の回に使います。同じエッジでの競合には頼りません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,5 +2,5 @@
   clocking cb @(posedge clk);
     input data;
   endclocking
-  always @(posedge clk) $display("%h", cb.data);
+  always @(cb) $display("%h", cb.data);
 endmodule
```

## 検出範囲と根拠

クロッキングブロックと同じ信号、同じ向きのエッジを待った直後に、その入力クロッキング変数を読む箇所を調べます。仮想インターフェースとインターフェースポートの接続も追います。`iff` 付きのエッジ、間に遅延や別の待機がある場合、`@(cb)` で待つ場合は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clocking` | `"cb"` |
| `event` | `"posedge clk"` |
| `signal` | `"data"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 14.10、14.13 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_time.cpp) · [回帰試験](../../../tests/test_semantics_time.py)

---

[← KL-TB-039](KL-TB-039.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
