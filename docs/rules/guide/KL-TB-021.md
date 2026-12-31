# KL-TB-021　更新したカウンタを経由する同一エッジの競合

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

`ticks` を 3 から 4 に増やす立ち上がりを考えます。ブロッキング代入で更新すると、連続代入が反映される時点により別の処理が読む `ready` は変わり得ます。

![先に読む → ticks = 3 → ready = 1 → 受理する。更新が先 → ticks = 4 → ready = 0 → 受理しない。同一時刻でも処理順に依存します。更新を NBA 領域へ送ると旧値で判定できます。](figures/KL-TB-021.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, output logic accepted);
  int ticks = 0;
  wire ready = ticks % 4 != 0;
  always @(posedge clk) ticks = ticks + 1;
  always @(posedge clk) accepted <= ready;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-021 --lang ja demo.sv
```

**4 行 25 列** に `KL-TB-021` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 現在のサイクルで判定する | カウンタの更新をノンブロッキング代入に変え、同じエッジの全受信側が更新前の値を読めるようにします。 |
| 次のサイクルの条件を作る | 受信側のサンプリングより早い時点で条件を作ります。反対エッジを使う場合は半周期の余裕も確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, output logic accepted);
   int ticks = 0;
   wire ready = ticks % 4 != 0;
-  always @(posedge clk) ticks = ticks + 1;
+  always @(posedge clk) ticks <= ticks + 1;
   always @(posedge clk) accepted <= ready;
 endmodule
```

## 検出範囲と根拠

クロック同期のブロッキング代入から遅延のない連続代入やネット宣言を最大 3 段たどり、別の処理や直結した子の同じエッジでの読み出しを照合します。全実行順は探索しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `edge` | `"posedge clk"` |
| `sampled` | `"ready"` |
| `variable` | `"ticks"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.6、4.7、10.4 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_edges.cpp) · [回帰試験](../../../tests/test_verify_edges.py)

---

[← KL-TB-020](KL-TB-020.md) · [索引](README.md) · [KL-TB-022 →](KL-TB-022.md)
