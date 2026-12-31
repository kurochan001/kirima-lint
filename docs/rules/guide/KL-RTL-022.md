# KL-RTL-022　同期化の段間に入った論理

[全 50 規則](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

`meta` から次段までに `& en` があると、初段の出力が落ち着いてからゲートと配線を経て次段へ届く必要があります。`en` も変化すれば、初段の値だけから次段の入力を予測できません。

![受信初段と次段の間に AND が入る。en も次段の入力に影響する。](figures/KL-RTL-022.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, en, output logic q);
  logic req, meta;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge dst) begin
    meta <= req;
    q <= meta & en;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-022 demo.sv
```

**6 行 15 列** に `KL-RTL-022` が 1 件（`advice`、終了値 `0`）。関連位置は送信元 FF（3 行 28 列）、受信初段（5 行 5 列）、次段 FF（6 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同期後の値をマスクする | 対照例では `synced` を追加し、出力側で `en` と演算します。`q` は組み合わせ出力に変わり、クロック間の `en` の変化も反映します。 |
| 登録された出力が必要 | 安定した同期化出力と受信側の `en` を別の FF で取り込みます。増える段数と、どの周期の `en` を使うべきかを確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic src, dst, d, en, output logic q);
-  logic req, meta;
+  logic req, meta, synced;
   always_ff @(posedge src) req <= d;
@@ -5,4 +5,5 @@
     meta <= req;
-    q <= meta & en;
+    synced <= meta;
   end
+  assign q = synced & en;
 endmodule
```

**確認方法**　初段から次段までの論理と配線を確認し、同期化段数、許容遅延、出力レイテンシをそれぞれ見積もります。

## 検出範囲と根拠

- **検出条件**　受信初段を含む簡単なビット演算、論理積・論理和、`!` や `~` を次段が取り込む形。式を直接書く場合と 1 段の連続代入を扱います。
- **対象外・限界**　深い論理や階層越しは追いません。論理遅延の大きさや `en` 自身の同期状態は判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 受信初段 | `firstStage` | `meta` |
| 演算の入力 | `inputs` | `["meta", "en"]` |
| 演算子 | `operator` | `&` |
| 次段のエッジ | `outputEdge` | `posedge` |
| 次段の出力 | `outputs` | `["q"]` |
| 送信元 | `source` | `req` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc-stages) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-021　同期化初段の出力が分岐](KL-RTL-021.md) · [KL-RTL-023　同期化の次段が反対エッジで動く](KL-RTL-023.md) · [KL-RTL-024　同期化初段の手前にある送信側の論理](KL-RTL-024.md)

---

[← KL-RTL-021](KL-RTL-021.md) · [索引](README.md) · [KL-RTL-023 →](KL-RTL-023.md)
