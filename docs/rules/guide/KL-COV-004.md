# KL-COV-004　ベクトルとビットが矛盾するカバー

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`tb` · `--check` · **助言**

`q == 2'd2` なら `q[0]` は 0 です。同時にこのビットの 1 を要求すると、どの入力でもこのカバーは成立しません。

![元の目標 → q は 2 → 下位ビットは 0 → 同時に 1 を要求。対照の目標 → q は 2 → 下位ビットは 0 → 同時に 0 を要求。論理積の各項を同じサンプルの値で評価します。](figures/KL-COV-004.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en, input logic [1:0] q);
  cp_arc: cover property (@(posedge clk) en && q == 2'd2 && q[0]);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-004 --lang ja demo.sv
```

**2 行 61 列** に `KL-COV-004` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 状態 2 の下位ビットを確認する | 対照例は下位ビットが 0 であることを要求します。 |
| 別のサンプルでビットの変化を確認する | 遷移元と遷移先のどちらの値を見たいか決め、サンプル時点を分けます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, en, input logic [1:0] q);
-  cp_arc: cover property (@(posedge clk) en && q == 2'd2 && q[0]);
+  cp_arc: cover property (@(posedge clk) en && q == 2'd2 && !q[0]);
 endmodule
```

## 検出範囲と根拠

明示したクロックの単一サンプルで、符号なしベクトルの等値比較と同じ信号のビットまたはその論理否定を照合します。論理和の選択肢をすべて必須とは解釈しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `index` | `0` |
| `lsbOffset` | `0` |
| `requiredBit` | `1` |
| `signal` | `"q"` |
| `value` | `2` |
| `width` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、16.14 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_cover.cpp) · [回帰試験](../../../tests/test_unr_cover.py)

---

[← KL-COV-003](KL-COV-003.md) · [索引](README.md) · [KL-COV-005 →](KL-COV-005.md)
