# KL-RTL-016　非同期リセットのエッジと条件の不一致

[全 50 規則](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check` · **助言**

`!rst_n` は Low で真です。しかし `posedge rst_n` が捉える 0→1 は解除の瞬間です。クロックが静止したまま 1→0 になっても処理が起動せず、逆に解除時には通常側の `d` を取り込み得ます。

![clk は停止中。posedge rst_n で起動した時点には !rst_n が 0。](figures/KL-RTL-016.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, d, output logic q);
  always_ff @(posedge clk or posedge rst_n)
    if (!rst_n) q <= 1'b0;
    else q <= d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-016 demo.sv
```

**2 行 38 列** に `KL-RTL-016` が 1 件（`advice`、終了値 `0`）。関連位置はリセット条件（3 行 10 列）、クロック（2 行 23 列）、リセットの宣言（1 行 30 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Low で非同期にクリアする | 対照例のように `negedge rst_n` と `if (!rst_n)` を組み合わせます。解除時の同期化方針は別に確認します。 |
| High で非同期にクリアする | `posedge` と正論理の条件を組み合わせます。上位階層の反転を追ってから信号名も整えます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, rst_n, d, output logic q);
-  always_ff @(posedge clk or posedge rst_n)
+  always_ff @(posedge clk or negedge rst_n)
     if (!rst_n) q <= 1'b0;
```

**確認方法**　クロックを止めた状態でリセットをかけ、解除する順に考えます。データ更新が起きるべきイベントを整理します。

## 検出範囲と根拠

- **検出条件**　2 信号のエッジと先頭の `if/else` を照合します。直接条件、反転、既知 1 ビット値との等値・不等値比較を扱い、真側は既知定数、偽側は共通の代入先に信号を入れる形です。
- **対象外・限界**　同期リセット、複合条件、X/Z を含む初期値、部分代入。名前の `_n` だけでは判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| Low で有効か | `activeLow` | `true` |
| リセット時の代入先 | `assignedInReset` | `["q"]` |
| クロック | `clock` | `clk` |
| リセット信号 | `reset` | `rst_n` |
| 指定したリセットエッジ | `resetEdge` | `posedge` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4.2、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-quality) · [実装](../../../src/sequential.cpp) · [回帰試験](../../../tests/test_quality.py)

## 関連規則

[KL-RTL-013　非同期リセットで一部のレジスタだけを初期化](KL-RTL-013.md) · [KL-RTL-026　非同期リセット分岐で可変信号を取り込む](KL-RTL-026.md)

---

[← KL-RTL-015](KL-RTL-015.md) · [索引](README.md) · [KL-RTL-017 →](KL-RTL-017.md)
