# KL-RTL-019　同じ信号のリコンバージェンス

[規則一覧](README.md) · [用語](README.md#glossary) · [CDC と同期化経路](README.md#cdc)　／　`rtl` · `--check` · **助言**

リコンバージェンス（reconvergence、再収束）は、別経路を通った信号が再び論理演算で合流することです。ここでは 1 本の `req` を 2 組の同期化回路が別々に取り込みます。`a2` が先に 1 になり `b2` が 0 のままの 1 周期だけ、XOR が 1 になる可能性があります。

![同じ req を別々にサンプルし、2 本の出力を XOR で再結合する。](figures/KL-RTL-019.svg)

同じ立ち上がりを片側だけが 1 周期遅れて観測した例です。

| 受信周期 | `a2` | `b2` | `a2 ^ b2` |
|---|---|---|---|
| n | 0 | 0 | 0 |
| n + 1 | 1 | 0 | **1** |
| n + 2 | 1 | 1 | 0 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, d, output logic q);
  logic req, a1, a2, b1, b2;
  always_ff @(posedge src) req <= d;
  always_ff @(posedge dst) begin
    a1 <= req;
    a2 <= a1;
    b1 <= req;
    b2 <= b1;
  end
  assign q = a2 ^ b2;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-019 demo.sv
```

**10 行 17 列** に `KL-RTL-019` が 1 件（`advice`、終了値 `0`）。関連位置は左辺の送信元 FF（3 行 28 列）、左辺の同期化初段（5 行 5 列）、左辺の同期化出力（6 行 5 列）、右辺の同期化初段（7 行 5 列）、右辺の同期化出力（8 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じ値を複数箇所で使う | 同期化を 1 系統に集約し、最終段から分配します。元の XOR は正常時には常に 0 になるので、比較器の目的も再確認します。 |
| 変化をパルスにしたい | 対照例は同期化した `a2` とその 1 周期前の `b1` を比較します。これは両エッジの検出器です。独立した回路間の不一致を監視する機能とは異なります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic src, dst, d, output logic q);
-  logic req, a1, a2, b1, b2;
+  logic req, a1, a2, b1;
   always_ff @(posedge src) req <= d;
@@ -6,6 +6,5 @@
     a2 <= a1;
-    b1 <= req;
-    b2 <= b1;
+    b1 <= a2;
   end
-  assign q = a2 ^ b2;
+  assign q = a2 ^ b1;
 endmodule
```

**確認方法**　送信側に一度だけ変化を与え、片方の受信を 1 周期遅らせた場合に、余分なイベントを下流が受理しないか確認します。

## 検出範囲と根拠

- **検出条件**　送信元が同じ 1 ビットで、受信側の初段が異なる 2 段以上の FF 列。出力同士の論理演算や比較を調べます。`left.source` と `right.source` は同じで、`firstStage` は異なります。
- **対象外・限界**　同期化済みの 1 本を分岐した形、階層越し、複雑な中間論理。2 経路の段数が同じでも到着周期が一致するとは限りません。 片側にマスクを挟む合流は [020](KL-RTL-020.md) だけの対象です。同じ信号では指摘しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 受信クロック | `destinationClock` | `dst` |
| 受信側のエッジ | `destinationEdge` | `posedge` |
| 左経路の受信初段 | `left.firstStage` | `a1` |
| 左経路の同期化出力 | `left.output` | `a2` |
| 左経路の送信元 | `left.source` | `req` |
| 左経路の同期化段数 | `left.stages` | `2` |
| 演算子 | `operator` | `^` |
| 右経路の受信初段 | `right.firstStage` | `b1` |
| 右経路の同期化出力 | `right.output` | `b2` |
| 右経路の送信元 | `right.source` | `req` |
| 右経路の同期化段数 | `right.stages` | `2` |
| 送信クロック | `sourceClock` | `src` |
| 送信側のエッジ | `sourceEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#cdc) · [実装](../../../src/cdc.cpp) · [回帰試験](../../../tests/test_cdc.py)

## 関連規則

[KL-RTL-017　マルチビット CDC とワードの整合性](KL-RTL-017.md) · [KL-RTL-020　別々の信号のリコンバージェンス](KL-RTL-020.md) · [KL-RTL-021　同期化初段の出力が分岐](KL-RTL-021.md)

---

[← KL-RTL-018](KL-RTL-018.md) · [索引](README.md) · [KL-RTL-020 →](KL-RTL-020.md)
