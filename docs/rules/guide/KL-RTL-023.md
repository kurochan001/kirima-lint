# KL-RTL-023　同期化の次段が反対エッジで動く

[全 50 規則](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

`meta` は立ち上がりで更新され、`q` は直後の立ち下がりで取り込みます。周期が 10 ns で High 幅が 4 ns なら、エッジの間は 4 ns です。配線遅延やセットアップ時間などを考えると、安定化に使える時間はさらに短くなります。

![初段は立ち上がり、次段は立ち下がり。間隔は dst の High 幅。](figures/KL-RTL-023.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, output logic q);
  logic req, meta;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge dst) meta <= req;
  always_ff @(negedge dst) q <= meta;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-023 demo.sv
```

**5 行 28 列** に `KL-RTL-023` が 1 件（`advice`、終了値 `0`）。関連位置は送信元 FF（3 行 28 列）、受信初段（4 行 28 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 通常の同期化列 | 対照例では両方を立ち上がりにそろえます。次段で観測できるのは次の立ち上がりになるため、後続の取り込み時刻を見直します。 |
| 反対エッジでの利用が必須 | 同じエッジで同期化を終えてから変換する案を検討します。意図した両エッジ設計なら最短の High 幅・Low 幅から制約を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -4,3 +4,3 @@
   always_ff @(posedge dst) meta <= req;
-  always_ff @(negedge dst) q <= meta;
+  always_ff @(posedge dst) q <= meta;
 endmodule
```

**確認方法**　立ち上がりから立ち下がりなら High 幅、逆なら Low 幅です。平均のデューティ比だけで判断しないようにします。

## 検出範囲と根拠

- **検出条件**　1 ビット経路で同じ受信クロックの反対エッジの FF が初段を直接読む形。`destinationEdge` と `outputEdge` を比較します。
- **対象外・限界**　同じエッジ、別のクロック信号、段間に入った複雑な論理。デューティ比やタイミング違反は算出しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 受信初段 | `firstStage` | `meta` |
| 次段のエッジ | `outputEdge` | `negedge` |
| 次段の出力 | `outputs` | `["q"]` |
| 送信元 | `source` | `req` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc-stages) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-021　同期化初段の出力が分岐](KL-RTL-021.md) · [KL-RTL-022　同期化の段間に入った論理](KL-RTL-022.md) · [KL-RTL-015　論理演算で作るクロック](KL-RTL-015.md)

---

[← KL-RTL-022](KL-RTL-022.md) · [索引](README.md) · [KL-RTL-024 →](KL-RTL-024.md)
