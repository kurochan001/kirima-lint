# KL-RTL-015　論理演算で作るクロック

[全 50 規則](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check` · **助言**

`clk=1` の間に `en` が 0 から 1 になると、`gated = clk & en` も 0 から 1 になります。`clk` に新しい立ち上がりがなくても `q` が更新され得ます。途中で `en` が下がれば High 幅も短くなります。

![clk が High の途中でも、en の立ち上がりで gated にエッジが生じる。](figures/KL-RTL-015.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, d, output logic q);
  wire gated = clk & en;
  always_ff @(posedge gated) q <= d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-015 demo.sv
```

**3 行 23 列** に `KL-RTL-015` が 1 件（`advice`、終了値 `0`）。関連位置はクロックの生成箇所（2 行 20 列）、論理入力の宣言（1 行 25 列）、論理入力の宣言（1 行 30 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 更新回数だけを制御する | 対照例では元のクロックで起動し、`if (en)` で更新を制限します。High 途中のイネーブル変化での取り込みはなくなります。 |
| クロック配線自体を止めたい | 対象技術のゲーティング手段を選び、イネーブルの安定期間、テスト時のバイパス、生成クロックの制約を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,4 +1,3 @@
 module demo(input logic clk, en, d, output logic q);
-  wire gated = clk & en;
-  always_ff @(posedge gated) q <= d;
+  always_ff @(posedge clk) if (en) q <= d;
 endmodule
```

**確認方法**　High の途中、立ち上がり直前、立ち下がり直前に `en` が変わったときの取り込み回数を数えます。

## 検出範囲と根拠

- **検出条件**　1 ビットのエッジ式または直前 1 段の連続代入で、異なる 1 ビット信号の論理演算や 3 信号の条件演算を調べます。通常の `always` は単一のノンブロッキング代入に限定します。
- **対象外・限界**　単なる配線、反転、定数との演算、専用セル内部。グリッチの発生や最小パルス幅は確定できません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クロック | `clock` | `gated` |
| 起動エッジ | `edge` | `posedge` |
| 演算の入力 | `inputs` | `["clk", "en"]` |
| 演算子 | `operator` | `&` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、9.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-quality) · [実装](../../../src/sequential.cpp) · [回帰試験](../../../tests/test_quality.py)

## 関連規則

[KL-RTL-016　非同期リセットのエッジと条件の不一致](KL-RTL-016.md) · [KL-RTL-023　同期化の次段が反対エッジで動く](KL-RTL-023.md)

---

[← KL-RTL-014](KL-RTL-014.md) · [索引](README.md) · [KL-RTL-016 →](KL-RTL-016.md)
