# KL-SVA-011　長さの違うシーケンスの and

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

シーケンスの `and` は開始点をそろえます。左が 1 拍後、右が 2 拍後に一致すると、前件の終端は遅い方の 2 拍後です。

![長さが異なる → t で同時に開始 → 左 t+1、右 t+2 → 後件は t+2 から。長さをそろえる → t で同時に開始 → 左右とも t+2 → 後件は t+2 から。後件の開始時点が同じでも、左の b を調べる時点は異なります。](figures/KL-SVA-011.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assert property (@(posedge clk) ((a ##1 b) and (b ##2 c)) |-> a);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-011 --lang ja demo.sv
```

**2 行 46 列** に `KL-SVA-011` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 両方の成立を待つ | 元の記述を保ちます。`\|=>` なら遅い方の終端からさらに 1 拍後に後件が始まります。 |
| 終端もそろえる | 対照例は左の検査を 1 拍遅らせます。長さを変えずに `intersect` へ置き換えるとこの前件は一致しません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assert property (@(posedge clk) ((a ##1 b) and (b ##2 c)) |-> a);
+  assert property (@(posedge clk) ((a ##2 b) and (b ##2 c)) |-> a);
 endmodule
```

## 検出範囲と根拠

前件が固定長の二つのシーケンスを `and` で結ぶ形で、左右の終端が異なる場合に限ります。JSON の三つのオフセットは共通の開始点を基準にします。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `consequentStart` | `2` |
| `disableIff` | `false` |
| `implication` | `"\|->"` |
| `leftEnd` | `1` |
| `rightEnd` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9、16.12 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_endpoints.cpp) · [回帰試験](../../../tests/test_sva_endpoints.py)

---

[← KL-SVA-010](KL-SVA-010.md) · [索引](README.md) · [KL-SVA-012 →](KL-SVA-012.md)
