# KL-RTL-033　全符号を列挙した case の default

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

2 ビットの値 0〜3 をすべて列挙すると、通常の `case` で `default` に入るには選択値に X か Z が必要です。初期化漏れなどで 4 値のシミュレーションだけが通る場合があります。

![2 値の選択値 → 00、01、10、11 → すべて列挙済み → 既定の処理なし。4 値の選択値 → 例として 0X → 各項目に不一致 → default に入る。X/Z を含む選択値が実際に生じるかは、リセットと駆動元に依存します。](figures/KL-RTL-033.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, input logic [1:0] q, output logic hit);
  always_ff @(posedge clk) case (q)
    2'd0, 2'd1, 2'd2, 2'd3: hit <= 1'b0;
    default: hit <= 1'b1;
  endcase
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-033 --lang ja demo.sv
```

**4 行 5 列** に `KL-RTL-033` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| X/Z 時の復帰を確認する | 既定の処理を保ち、初期化直後などの 4 値波形を調べます。 |
| 未使用の 2 値符号からも復帰する | 対照例は値 3 を既定の処理に回します。既存の動作が変わるので、仕様で 3 を予約しているときに限ります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic clk, en, input logic [1:0] q, output logic hit);
   always_ff @(posedge clk) case (q)
-    2'd0, 2'd1, 2'd2, 2'd3: hit <= 1'b0;
+    2'd0, 2'd1, 2'd2: hit <= 1'b0;
     default: hit <= 1'b1;
   endcase
 endmodule
```

## 検出範囲と根拠

4 値の変数またはネットを使う通常の `case` に限ります。既知の定数で全符号を埋め、既定の処理が空でない場合に報告します。列挙型の要素数だけでは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `binaryValues` | `4` |
| `selector` | `"q"` |
| `width` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.5 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_case.cpp) · [回帰試験](../../../tests/test_unr_case.py)

---

[← KL-RTL-032](KL-RTL-032.md) · [索引](README.md) · [KL-RTL-034 →](KL-RTL-034.md)
