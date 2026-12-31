# KL-SYNTH-001　RTL プロセス内の遅延指定

[全 50 規則](README.md) · [用語](README.md#glossary) · [合成方針](README.md#synth)　／　`rtl` · `--synthesis portable` · **警告**

`q <= #1 d` は文の実行時に `d` を評価し、指定時間後の更新を予約します。`#1` はそのスコープの時間単位で数えます。1 クロック分のレジスタを追加する意味にはなりません。

![時間単位が 1 ns、次の立ち上がりが 20 ns の場合。遅延付き → 10 ns で clk ↑ → d を評価 → 11 ns に更新。遅延なし → 10 ns で clk ↑ → d を評価 → 10 ns 内で更新。](figures/KL-SYNTH-001.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, d, output logic q);
  always_ff @(posedge clk) q <= #1 d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --synthesis portable demo.sv
```

**2 行 33 列** に `KL-SYNTH-001` が 1 件（`warning`、終了値 `1`）。関連位置はRTL プロセス（2 行 3 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じエッジで更新する FF | 対照例は遅延を外します。同じシミュレーション時刻のノンブロッキング更新に変わるので、観測側のサンプリング時点も確認します。 |
| 所定の時間を待つ | サイクル仕様なら FF 列やカウンタを設計します。検証用の伝搬遅延ならモデルを TB 側に分離します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, d, output logic q);
-  always_ff @(posedge clk) q <= #1 d;
+  always_ff @(posedge clk) q <= d;
 endmodule
```

**確認方法**　クロック周期を倍にしたときに期待する待ち時間も倍になるのか、物理時間が固定なのかを整理します。

## 検出範囲と根拠

- **検出条件**　`portable` 方針で RTL プロセス本体にある遅延制御を検出します。`process` が処理の種類、`construct` が対象です。
- **対象外・限界**　クロックのイベント制御自体や、呼び出したタスク内部までは調べません。任意のデバイスの合成可否を予測する規則ではありません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 対象の構文 | `construct` | `delay` |
| 合成方針 | `policy` | `portable` |
| プロセスの種類 | `process` | `AlwaysFF` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-defaults) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_rtl.py)

## 関連規則

[KL-SYNTH-002　RTL 内の動的配列・クラス生成](KL-SYNTH-002.md) · [KL-TB-008　ファイル順による時間単位・精度の変化](KL-TB-008.md)

---

[← KL-RTL-030](KL-RTL-030.md) · [索引](README.md) · [KL-SYNTH-002 →](KL-SYNTH-002.md)
