# KL-RTL-017　マルチビット CDC とワードの整合性

[規則一覧](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check` · **助言**

マルチビット CDC（Multi-bit CDC）は複数ビットをクロック境界越しに渡すことです。送信値が `8'h03` から `8'h04` に変わるとき、下位 2 ビットだけ先に変わると、受信側はどちらにもない `8'h00` を読む可能性があります。各ビットが最終的に安定しても、同じワードを受け取れたとは限りません。

![下位 2 ビットが先に変化すると、途中で 00（16 進）を読み得る。](figures/KL-RTL-017.svg)

下位 3 ビットだけを見ると、先に変化する桁で観測値が変わります。これは遅延の差を仮定した説明例です。

| 受信時点 | ビット 2 | ビット 1・0 | 受信値 |
|---|---|---|---|
| 変化前 | 0 | 11 | `8'h03` |
| 下位 2 ビットが先に変化した場合 | 0 | 00 | `8'h00` |
| 逆にビット 2 が先に変化した場合 | 1 | 11 | `8'h07` |
| 変化後 | 1 | 00 | `8'h04` |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic src, dst, input logic [7:0] d, output logic [7:0] q);
  logic [7:0] word_in;
  always_ff @(posedge src) word_in <= d;
  always_ff @(posedge dst) q <= word_in;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-017 demo.sv
```

**4 行 33 列** に `KL-RTL-017` が 1 件（`advice`、終了値 `0`）。関連位置はバスの更新（3 行 28 列）、書き手のクロック（3 行 23 列）、読み手のクロック（4 行 23 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同期関係のあるクロック | 対照例は同じクロックにした比較用の構成です。実機では生成元、分周、位相と全ビットのタイミング制約を確認します。クロック名だけを置換すると回路の動作が変わります。 |
| 非同期でワードを渡す | 送信側がデータを保持し、要求と応答で取り込み時点を合意する方式や非同期 FIFO を検討します。各ビットに独立した 2 段 FF を置くだけではワードの整合性を保証できません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -3,3 +3,3 @@
   always_ff @(posedge src) word_in <= d;
-  always_ff @(posedge dst) q <= word_in;
+  always_ff @(posedge src) q <= word_in;
 endmodule
```

**確認方法**　送信側が次のワードに更新できる最も早い時点と、受信側が読む最も遅い時点を比較します。別々の同期化出力を再結合する場合は 019・020 も確認します。

## 検出範囲と根拠

- **検出条件**　異なるクロック信号の 2 プロセス間で、同じ幅の 2 ビット以上を変数全体へ直接ノンブロッキング代入する形。単一転送と、既知定数に戻す単純な非同期リセット付き転送を扱います。
- **対象外・限界**　1 ビット、条件付き取り込み、部分選択、別名の配線を介した経路。異なるクロック名でも同期関係がある場合があります。

**既知の見逃し**　例の `q <= word_in;` と同じブロックで有効信号も更新する形は、現在の単一転送の検査から外れます。[評価回路での確認結果](../../EVALUATION.ja.md#rtl-review)と [Issue #2](https://github.com/kurochan001/kirima-lint/issues/2) を参照してください。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 読み手のクロック | `readerClock` | `dst` |
| 読み手のエッジ | `readerEdge` | `posedge` |
| 読み手の代入先 | `readerTarget` | `q` |
| 対象信号 | `signal` | `word_in` |
| 信号幅 | `width` | `8` |
| 書き手のクロック | `writerClock` | `src` |
| 書き手のエッジ | `writerEdge` | `posedge` |

[CDC の用語と分類](README.md#cdc) · [追跡範囲と参考資料](../README.ja.md#cdc) · [RTL の評価例](../../EVALUATION.ja.md#rtl-review)

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-quality) · [実装](../../../src/sequential.cpp) · [回帰試験](../../../tests/test_quality.py)

## 関連規則

[KL-RTL-019　同じ信号のリコンバージェンス](KL-RTL-019.md) · [KL-RTL-020　別々の信号のリコンバージェンス](KL-RTL-020.md) · [KL-RTL-024　同期化初段の手前にある送信側の論理](KL-RTL-024.md)

---

[← KL-RTL-016](KL-RTL-016.md) · [索引](README.md) · [KL-RTL-018 →](KL-RTL-018.md)
