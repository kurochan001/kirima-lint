# KL-RTL-037　初期値と代入先にない状態

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

この回路は 0 から始まり、更新後の値も 0、1、2 のいずれかです。状態 3 からの復帰処理があっても、通常の更新で 3 に入る経路は見当たりません。

![通常の更新 → 初期状態は 0 → 0 → 1 → 2 → 2 から 0 に戻る。遷移先を変更 → 初期状態は 0 → 0 → 1 → 2 → 2 から 3 へ進む。入力で更新が許可されたときの例です。状態の一覧と代入先を区別します。](figures/KL-RTL-037.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en);
  logic [1:0] q = 2'd0;
  always_ff @(posedge clk)
    if (en) case (q)
      2'd0: q <= 2'd1;
      2'd1: q <= 2'd2;
      2'd2: q <= 2'd0;
      2'd3: q <= 2'd0;
      default: ;
    endcase
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-037 --lang ja demo.sv
```

**8 行 7 列** に `KL-RTL-037` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 異常状態から復帰する | 回復処理を保ち、異常注入を行う検査と通常時の検査を分けます。 |
| 通常動作でも 3 を使う | 対照例は 2 の次に 3 へ進みます。新たな遷移で周期が変わります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,7 +4,7 @@
     if (en) case (q)
       2'd0: q <= 2'd1;
       2'd1: q <= 2'd2;
-      2'd2: q <= 2'd0;
+      2'd2: q <= 2'd3;
       2'd3: q <= 2'd0;
       default: ;
     endcase
```

## 検出範囲と根拠

初期値を持つ符号なしの内部変数で、単一の `always_ff` 内の全体への定数代入を調べます。同じ手続きで `case` の選択値となる変数の単独ラベルと直接の等値条件が対象です。代入値が存在しても到達の保証はありません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `initial` | `0` |
| `knownValues` | `[0, 1, 2]` |
| `selector` | `"q"` |
| `target` | `"case"` |
| `value` | `3` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、12.5 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_states.cpp) · [回帰試験](../../../tests/test_unr_states.py)

---

[← KL-RTL-036](KL-RTL-036.md) · [索引](README.md) · [KL-RTL-038 →](KL-RTL-038.md)
