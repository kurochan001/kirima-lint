# KL-RTL-036　同じ時刻で上書きするパルス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

同じ手続きで 1 を書いた直後に 0 を書くと、途中の変化を時刻ごとの確定値では観測できません。イベントごとに変化を見る場合と測定結果が異なり得ます。

![同じ時刻 → 直前は 0 → 1 の直後に 0 → 確定値は 0。クロックごと → 直前は 0 → en が 1 で更新 → 次の更新まで 1。同じ時刻の途中の変化が、確定値の差として残るとは限りません。](figures/KL-RTL-036.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en);
  logic pulse = 1'b0;
  always @(posedge clk) begin
    pulse = 1'b1;
    pulse = 1'b0;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-036 --lang ja demo.sv
```

**4 行 5 列** に `KL-RTL-036` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| その時刻内の変化を調べる | イベントを記録し、集計器がいつ値を比較するか確認します。 |
| クロック単位の信号を作る | 対照例は `en` を登録します。1 拍のパルスが必要なら入力の幅も確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,6 @@
 module demo(input logic clk, en);
   logic pulse = 1'b0;
   always @(posedge clk) begin
-    pulse = 1'b1;
-    pulse = 1'b0;
+    pulse <= en;
   end
 endmodule
```

## 検出範囲と根拠

単一クロックの手続きで、内部 1 ビット変数への逆の定数のブロッキング代入が隣り合う形です。遅延を挟む場合やノンブロッキング代入は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"clk"` |
| `edge` | `"posedge"` |
| `firstValue` | `1` |
| `nextValue` | `0` |
| `signal` | `"pulse"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4、10.4 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_toggle.cpp) · [回帰試験](../../../tests/test_unr_toggle.py)

---

[← KL-RTL-035](KL-RTL-035.md) · [索引](README.md) · [KL-RTL-037 →](KL-RTL-037.md)
