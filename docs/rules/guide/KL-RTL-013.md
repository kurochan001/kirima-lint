# KL-RTL-013　非同期リセットで一部のレジスタだけを初期化

[全 50 規則](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check`（実験） · **助言**

リセットで `valid` は 0 になりますが、`q` は更新されません。起動直後なら X、動作中のリセットなら直前のデータが残り得ます。出力の有効期間を決める信号があると、データのリセット省略が意図的な場合もあります。

![動作中にリセットをかけた例。valid が 0 の間も q の値は残る。制御 valid → 有効なデータ 1 → rst_n ↓ → valid = 0。データ q → q = 1 → 代入なし → q = 1 を保持。](figures/KL-RTL-013.svg)

## 検出例

`demo.sv`

```systemverilog
module registers(input logic clk, rst_n, d, output logic q, valid);
  always_ff @(posedge clk or negedge rst_n) begin
    if (!rst_n) valid <= 1'b0;
    else begin
      q <= d;
      valid <= 1'b1;
    end
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-013 demo.sv
```

**5 行 7 列** に `KL-RTL-013` が 1 件（`advice`、終了値 `0`）。関連位置はリセット条件（3 行 10 列）、非同期エッジ（2 行 38 列）、レジスタの宣言（1 行 58 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 無効時も値を観測する | 対照例は `q` も 0 に戻します。リセットの配線負荷と、初期値の変更によって異常が見えにくくならないかを確認します。 |
| 有効なデータだけを使う | 省略を維持するなら、すべての読み手が `valid` で取り込みを制限することを確認します。デバッグ用出力や比較器も含めます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,6 @@
   always_ff @(posedge clk or negedge rst_n) begin
-    if (!rst_n) valid <= 1'b0;
+    if (!rst_n) begin
+      q <= 1'b0;
+      valid <= 1'b0;
+    end
     else begin
```

**確認方法**　リセットが入力の途中で再度かかった場合に、古い `q` が次の有効データとして消費されないか追います。

## 検出範囲と根拠

- **検出条件**　異なる 1 ビットのクロックと非同期リセットを持つ `always_ff`。極性が一致し、通常側の全体代入の一部だけをリセット側で既知の定数へ戻す形です。`assignedInReset` と `variable` を比較します。
- **対象外・限界**　同期リセット、入れ子、初期値のある代入先、部分代入、他プロセスでの有効条件。全レジスタのリセットを要求しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| Low で有効か | `activeLow` | `true` |
| リセット時の代入先 | `assignedInReset` | `["valid"]` |
| クロック | `clock` | `clk` |
| 起動エッジ | `edge` | `posedge` |
| リセット信号 | `reset` | `rst_n` |
| 対象の変数 | `variable` | `q` |

この規則は実験中です。単純な記述に範囲を絞っており、対象外の経路は個別に確認してください。

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、9.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#experiments) · [実装](../../../src/sequential.cpp) · [回帰試験](../../../tests/test_sequential.py)

## 関連規則

[KL-RTL-004　初期値と専用プロセスの書き込み](KL-RTL-004.md) · [KL-RTL-016　非同期リセットのエッジと条件の不一致](KL-RTL-016.md) · [KL-RTL-026　非同期リセット分岐で可変信号を取り込む](KL-RTL-026.md)

---

[← KL-RTL-012](KL-RTL-012.md) · [索引](README.md) · [KL-RTL-014 →](KL-RTL-014.md)
