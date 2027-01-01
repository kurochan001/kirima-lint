# KL-SVA-002　常に真の前件で後件を要求

[規則一覧](README.md) · [用語](README.md#glossary) · [アサーション（SVA）](README.md#sva)　／　`tb` · `--check` · **助言**

`1 |=> ack` では前件が毎回成立し、次のサンプルで `ack` を要求します。`req` が長く 0 の区間にも要求が続きます。単一サンプルの前件で `|->` なら同じサンプルから後件を評価します。

![単一サンプルの前件と |=>。要求がない周期に差が出る。定数の前件 → 周期 n で req = 0 → 1 は常に真 → n+1 に ack が必要。req が前件 → 周期 n で req = 0 → 前件は偽 → この回の要求なし。](figures/KL-SVA-002.svg)

単一サンプルの前件について、周期 n に開始した判定だけを比較します。

| 周期 n の `req` | `1 \|=> ack` | `req \|=> ack` | `req \|-> ack` |
|---|---|---|---|
| 0 | n + 1 で要求 | 要求なし | 要求なし |
| 1 | n + 1 で要求 | n + 1 で要求 | n で要求 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, req, ack);
  assert property (@(posedge clk) 1 |=> ack);
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-SVA-002 demo.sv
```

**2 行 35 列** に `KL-SVA-002` が 1 件（`advice`、終了値 `0`）。関連位置はサンプリングイベント（2 行 22 列）、含意演算子（2 行 37 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 要求の次の周期だけ応答が必要 | 対照例では前件を `req` にします。`req` が連続して High なら各周期で要求になるため、立ち上がりだけかどうかも決めます。 |
| 毎周期維持する条件 | 最初のサンプルから必要なら直接 `ack` を検査する案があります。次周期の含意と開始時点が異なるため、起動時の仕様を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, req, ack);
-  assert property (@(posedge clk) 1 |=> ack);
+  assert property (@(posedge clk) req |=> ack);
 endmodule
```

**確認方法**　`req=0` の待機が続く場合と 1 周期だけ立つ場合を比べます。前件を変更したら、要求が一度も来ないまま検査が終わっていないかも確認します。

## 検出範囲と根拠

- **検出条件**　明示した単一エッジの `assert property` で、`|->` または `|=>` の単純な前件が既知の定数の真と分かる形です。
- **対象外・限界**　定数の偽は既存の `seq-no-match` を確認します。`disable iff`（`default disable iff` を含む）、手続き内の分岐に置いたアサーション、暗黙クロック、複雑なシーケンス、実際の評価回数は対象外です。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 前件の値 | `antecedent` | `true` |
| クロック | `clock` | `posedge clk` |
| 無効条件の有無 | `disableIff` | `false` |
| 含意演算子 | `implication` | `\|=>` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#sva) · [実装](../../../src/sva.cpp) · [回帰試験](../../../tests/test_sva.py)

## 関連規則

[KL-SVA-001　$past が必要とする履歴の不足](KL-SVA-001.md)

---

[← KL-SVA-001](KL-SVA-001.md) · [索引](README.md) · [KL-SVA-003 →](KL-SVA-003.md)
