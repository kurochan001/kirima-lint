# KL-SVA-001　$past が必要とする履歴の不足

[規則一覧](README.md) · [用語](README.md#glossary) · [アサーション（SVA）](README.md#sva)　／　`tb` · `--check` · **助言**

`$past(b)` は一つ前のサンプル時点の値を参照します。最初のイベントにはその時点がありません。例の 4 値入力では既定の過去値が X となるため、`a` が既知でも最初の比較が真にならないことがあります。

![最初のエッジで b = 1。2 回目のサンプルではその値を参照できる。1 回目 → ready = 0 → 過去の履歴なし → $past(b) は X。2 回目 → ready = 1 → 前回の b = 1 → $past(b) は 1。](figures/KL-SVA-001.svg)

最初の 2 回について、各エッジでサンプルした値を並べます。`ready` は対照例で使う履歴の有効フラグです。

| サンプル | `b` | `$past(b)` | `ready` | 対照例の比較 |
|---|---|---|---|---|
| 1 回目 | 1 | X | 0 | まだ行わない |
| 2 回目 | 0 | 1 | 1 | 今の `a` と前回の 1 を比較 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, a, b);
  bit ready;
  always_ff @(posedge clk) ready <= 1'b1;
  assert property (@(posedge clk) a == $past(b));
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-SVA-001 demo.sv
```

**4 行 40 列** に `KL-SVA-001` が 1 件（`advice`、終了値 `0`）。関連位置はサンプリングイベント（4 行 22 列）、参照する信号（1 行 33 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 履歴ができてから比較する | 対照例の 2 値 `ready` は初期値が 0 で、最初のエッジの更新後に 1 になります。次のサンプルから比較し、深さ N なら N 回分を数えます。 |
| リセットごとに履歴を作り直す | リセット後の有効サンプル数で開始条件を作ります。リセット中の評価停止と、過去のサンプルを使ってよい条件を分けて設計します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -3,3 +3,3 @@
   always_ff @(posedge clk) ready <= 1'b1;
-  assert property (@(posedge clk) a == $past(b));
+  assert property (@(posedge clk) ready |-> a == $past(b));
 endmodule
```

**確認方法**　最初の 2 エッジとリセット解除直後について、参照する過去の時点と比較の有効条件を並べます。

## 検出範囲と根拠

- **検出条件**　明示した単一エッジの `assert property` の単純な比較で、`$past(signal)` や `$past(signal, N)` が直接のオペランドの場合。`depth` は必要な履歴の深さです。
- **対象外・限界**　含意、`disable iff`（`default disable iff` を含む）、ゲート付き、手続き内の分岐に置いたアサーション、別クロック、複合条件。これらを付けるだけで有効な履歴が保証されるわけではありません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クロック | `clock` | `posedge clk` |
| 必要なサンプル数 | `depth` | `1` |
| 無効条件の有無 | `disableIff` | `false` |
| 4 値を含むか | `fourState` | `true` |
| 過去値を参照する信号 | `sampledSignal` | `b` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#sva) · [実装](../../../src/sva.cpp) · [回帰試験](../../../tests/test_sva.py)

## 関連規則

[KL-SVA-002　常に真の前件で後件を要求](KL-SVA-002.md) · [KL-RTL-013　非同期リセットで一部のレジスタだけを初期化](KL-RTL-013.md)

---

[← KL-UVM-024](KL-UVM-024.md) · [索引](README.md) · [KL-SVA-002 →](KL-SVA-002.md)
