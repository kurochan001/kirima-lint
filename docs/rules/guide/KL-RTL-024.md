# KL-RTL-024　同期化初段の手前にある送信側の論理

[全 50 規則](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

同じ送信エッジで `req` が上がり `permit` が下がっても、ゲートへの到着時刻には差があり得ます。短時間だけ両方が 1 になると `both` にパルスが生じます。受信初段がそれを取り込むと、後ろに FF が続いてもイベントとして伝わり得ます。

![送信側の 2 個の FF が作る論理値を、登録せずに受信側へ渡す。](figures/KL-RTL-024.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, e, output logic q);
  logic req, meta, permit;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge src) permit <= e;
  wire both = req && permit;
  always_ff @(posedge dst) begin
    meta <= both;
    q <= meta;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-024 demo.sv
```

**5 行 19 列** に `KL-RTL-024` が 1 件（`advice`、終了値 `0`）。関連位置は送信元 FF（3 行 28 列）、もう一方の送信元 FF（4 行 28 列）、受信初段（7 行 5 列）、次段 FF（8 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| レベルを伝える | 対照例は送信側で演算結果を登録します。更新が 1 送信周期遅れる点と、その値を受信側が読むまで保持できるかを確認します。 |
| イベントを漏らさず渡す | 必要な送信間隔と受信能力を決め、応答付きの転送やキューを検討します。短いパルスを単に登録するだけでは取りこぼしが残ります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -4,3 +4,4 @@
   always_ff @(posedge src) permit <= e;
-  wire both = req && permit;
+  logic both;
+  always_ff @(posedge src) both <= req && permit;
   always_ff @(posedge dst) begin
```

**確認方法**　送信元のペアが `01→10` と `10→01` に変わる場合を考え、どの瞬間の値を受信側に見せてよいか整理します。

## 検出範囲と根拠

- **検出条件**　送信側の同一クロック・エッジで動く異なる 2 個の 1 ビット FF、単純な 2 入力のビット論理または論理積・論理和、受信側の 2 段以上の FF 列を追います。
- **対象外・限界**　演算結果を送信側で登録した場合、外部入力で送信元が確定しない場合、複数段の演算。パルスの発生や幅は測定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 受信初段 | `firstStage` | `meta` |
| 演算の入力 | `inputs` | `["req", "permit"]` |
| 演算子 | `operator` | `&&` |
| 次段のエッジ | `outputEdge` | `posedge` |
| 次段の出力 | `outputs` | `["q"]` |
| 送信元 | `source` | `req` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc-stages) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-020　別々の信号のリコンバージェンス](KL-RTL-020.md) · [KL-RTL-022　同期化の段間に入った論理](KL-RTL-022.md) · [KL-RTL-017　マルチビット CDC とワードの整合性](KL-RTL-017.md)

---

[← KL-RTL-023](KL-RTL-023.md) · [索引](README.md) · [KL-RTL-025 →](KL-RTL-025.md)
