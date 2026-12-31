# KL-RTL-035　初期値へ戻らないフラグ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

初期値が 0 で、唯一の書き込みが 1 への更新なら、通常の動作では 1 から 0 への変化がありません。逆向きのフラグも同じように確認します。

![履歴を保持 → 初期値 0 → en で 1 に更新 → 0 への更新なし。入力を記録 → 初期値 0 → en が 1 なら 1 → en が 0 なら 0。トグルを方向別に確認します。立ち上がりの可否には刺激も関係します。](figures/KL-RTL-035.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en);
  logic seen = 1'b0;
  always_ff @(posedge clk)
    if (en) seen <= 1'b1;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-035 --lang ja demo.sv
```

**4 行 13 列** に `KL-RTL-035` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 一度立ったことを記憶する | 動作を保ち、戻り方向が必要な仕様か確認します。 |
| 現在の状態を記録する | 対照例では各クロックで `en` を記録します。保持する機能は失われます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo(input logic clk, en);
   logic seen = 1'b0;
   always_ff @(posedge clk)
-    if (en) seen <= 1'b1;
+    seen <= en;
 endmodule
```

## 検出範囲と根拠

初期値が既知の内部 1 ビット変数に対し、立ち上がりの `always_ff` が単一の条件付きノンブロッキング代入で逆の値だけを書く形です。その条件が実際に成立するかは別に調べます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"clk"` |
| `edge` | `"posedge"` |
| `initialValue` | `0` |
| `missingDirection` | `"fall"` |
| `signal` | `"seen"` |
| `writeValue` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、10.4 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_toggle.cpp) · [回帰試験](../../../tests/test_unr_toggle.py)

---

[← KL-RTL-034](KL-RTL-034.md) · [索引](README.md) · [KL-RTL-036 →](KL-RTL-036.md)
