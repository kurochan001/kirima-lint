# KL-RTL-021　同期化初段の出力が分岐

[全 50 規則](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

受信初段 `meta` がエッジ付近で変化した入力を取り込むと、出力の確定に時間を要することがあります。その出力を直接 2 個の FF が読むと、配線や取り込み条件の差で `q` と `r` が異なる値を保持し得ます。後で合流する演算がなくても確認する箇所です。

![初段は 1 個。その出力が次段の q と r に直接分かれる。](figures/KL-RTL-021.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, output logic q, r);
  logic req, meta;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge dst) begin
    meta <= req;
    q <= meta;
    r <= meta;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-021 demo.sv
```

**5 行 5 列** に `KL-RTL-021` が 1 件（`advice`、終了値 `0`）。関連位置は送信元 FF（3 行 28 列）、次段 FF（6 行 5 列）、次段 FF（7 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じ周期のコピーが必要 | まず 1 個の後段で受け、その出力を必要箇所へ分配します。複製レジスタが必要なら、安定した信号から同じ段数で分けます。 |
| 時系列の 2 点が必要 | 対照例は `r <= q` にしてさらに 1 周期遅らせます。`q` と `r` が同時に変わる仕様には使えません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -6,3 +6,3 @@
     q <= meta;
-    r <= meta;
+    r <= q;
   end
```

**確認方法**　初段の出力を使う先を列挙します。制御入力やデバッグ経路も含め、次段を通さない経路がないか確認します。

## 検出範囲と根拠

- **検出条件**　1 ビットの送信元から受信初段に入り、同じ受信エッジの複数の後段が初段を直接読む形。`outputs` は分岐先の一覧です。
- **対象外・限界**　初段が別々の経路は 019 の対象になり得ます。最終段からの分岐や取り込みの物理的な差はこの規則では判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 受信初段 | `firstStage` | `meta` |
| 次段のエッジ | `outputEdge` | `posedge` |
| 次段の出力 | `outputs` | `["q", "r"]` |
| 送信元 | `source` | `req` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc-stages) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-019　同じ信号のリコンバージェンス](KL-RTL-019.md) · [KL-RTL-022　同期化の段間に入った論理](KL-RTL-022.md) · [KL-RTL-023　同期化の次段が反対エッジで動く](KL-RTL-023.md)

---

[← KL-RTL-020](KL-RTL-020.md) · [索引](README.md) · [KL-RTL-022 →](KL-RTL-022.md)
