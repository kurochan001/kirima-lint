# KL-RTL-020　別々の信号のリコンバージェンス

[規則一覧](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

送信側の `(req,permit)` が `01` から `10` に変わるとします。送信側では両方が 1 の状態はありません。受信側で `req` の上昇だけが先に伝わると `(a2,b2)=11` となり、`q` が誤って立つ可能性があります。

![別の送信元を独立に同期化する。AND の入力が同じ時点の組とは限らない。](figures/KL-RTL-020.svg)

送信側で意図した状態は最初の `01` と最後の `10` だけです。中央の 2 行は到着順が異なる場合を表します。

| 受信側での到着順 | `a2`（要求） | `b2`（許可） | `a2 && b2` |
|---|---|---|---|
| 変化前 | 0 | 1 | 0 |
| 要求が先に上がる | 1 | 1 | **1** |
| 許可が先に下がる | 0 | 0 | 0 |
| 両方とも到着 | 1 | 0 | 0 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, e, output logic q);
  logic req, permit, a1, a2, b1, b2;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge src) permit <= e;
  always_ff @(posedge dst) begin
    a1 <= req;
    a2 <= a1;
    b1 <= permit;
    b2 <= b1;
  end
  assign q = a2 && b2;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-020 demo.sv
```

**11 行 17 列** に `KL-RTL-020` が 1 件（`advice`、終了値 `0`）。関連位置は左辺の送信元 FF（3 行 28 列）、左辺の同期化初段（6 行 5 列）、左辺の同期化出力（7 行 5 列）、右辺の送信元 FF（4 行 28 列）、右辺の同期化初段（8 行 5 列）、右辺の同期化出力（9 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じ時点の許可だけを渡す | 対照例は送信側で `d && e` をレジスタに取り込み、1 本だけを渡します。保持時間が短い許可を必ず伝えるには応答やイベント保持も必要です。 |
| 両信号を独立に使う | 古い許可と新しい要求の組み合わせが合法か決めます。組として必要なら、値を保持して有効通知と応答で受け渡す方法を検討します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,12 +1,8 @@
 module demo(input logic src, dst, d, e, output logic q);
-  logic req, permit, a1, a2, b1, b2;
-  always_ff @(posedge src) req <= d;
-  always_ff @(posedge src) permit <= e;
+  logic grant, a1;
+  always_ff @(posedge src) grant <= d && e;
   always_ff @(posedge dst) begin
-    a1 <= req;
-    a2 <= a1;
-    b1 <= permit;
-    b2 <= b1;
+    a1 <= grant;
+    q <= a1;
   end
-  assign q = a2 && b2;
 endmodule
```

**確認方法**　片方が先行する 2 通りを表にし、中間状態の `00` と `11` のどちらが許されるかを決めます。送信側で論理をまとめるなら 024 にも注意します。

## 検出範囲と根拠

- **検出条件**　同じ送信クロック・エッジで動く別の 1 ビット信号を、共通の受信クロックで各 2 段以上同期化し、演算で合流する形。同期化出力同士の直接演算に加え、片側だけが `&`・`&&`・`|`・`||` による 1 段のマスクを通る形も扱います。マスクの相手は、同期化経路に含まれない 1 ビットの変数またはネット（`!`・`~` による 1 回の反転も可）です。`left.source` と `right.source` が異なります。
- **対象外・限界**　送信クロックが不明な外部入力、ベクタで表現した FF 列、入れ子の複雑な合流。別信号の前後関係やプロトコルは推定しません。次のマスクも除きます。
  - 両側にマスクがある形。`(sel & a2) | (~sel & b2)` のように片方だけを選ぶ回路と区別できないためです。
  - 定数・パラメータ・ビット選択・比較式によるマスク、2 段以上のマスク、マスク結果の反転、途中の配線や変数を経た合流
- **意図した例外**　マスクが働く間は 2 信号が合流しない場合でも指摘が出ます。マスクを外した後に古い値と新しい値の組を使わないか確認してください。

**片側にマスクを挟む場合**　例の論理式を `(en & a2) && b2` に変えても、外側の `&&` に 1 件の指摘が出ます。関連位置にマスクの演算子が加わり、`evidence` ではマスクのある側に `mask.operator`（`&`）と `mask.signal`（`en`）、反転があれば `mask.inversion` が入ります。[評価回路での確認結果](../../EVALUATION.ja.md#rtl-review)も参照してください。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 左経路の受信初段 | `left.firstStage` | `a1` |
| 左経路の同期化出力 | `left.output` | `a2` |
| 左経路の送信元 | `left.source` | `req` |
| 左経路の同期化段数 | `left.stages` | `2` |
| 演算子 | `operator` | `&&` |
| 右経路の受信初段 | `right.firstStage` | `b1` |
| 右経路の同期化出力 | `right.output` | `b2` |
| 右経路の送信元 | `right.source` | `permit` |
| 右経路の同期化段数 | `right.stages` | `2` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-017　マルチビット CDC とワードの整合性](KL-RTL-017.md) · [KL-RTL-019　同じ信号のリコンバージェンス](KL-RTL-019.md) · [KL-RTL-024　同期化初段の手前にある送信側の論理](KL-RTL-024.md)

---

[← KL-RTL-019](KL-RTL-019.md) · [索引](README.md) · [KL-RTL-021 →](KL-RTL-021.md)
