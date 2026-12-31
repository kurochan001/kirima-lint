# KL-SVA-012　特定フォークの disable iff と判定時点

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

`kirimasim-formal` のフォーク版 `38d1670`（`svlang 6c25f24`）専用です。下の例で `a` が真、`b` が偽なら、その時点で違反が確定します。この版では次のサンプルでリセットが入ると違反が見えなくなる場合があります。

![本来の判定 → t で a が真 → 同じ t で b が偽 → t で違反が確定。対象版の挙動 → t で b が偽 → t+1 で無効化 → 違反が見えない例。言語上は正当な記述です。対象の実行版で判定時点を照合してください。](figures/KL-SVA-012.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assert property (@(posedge clk) disable iff (!rst_n) a |-> b ##1 c);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-012 --lang ja demo.sv
```

**2 行 35 列** に `KL-SVA-012` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 対象版で結果を照合する | 元の検査を残して固定長に分けた対照例も実行し、各ラベルの最初の違反を比較します。 |
| 別の版や別のツールで検査する | この規則は既定で無効です。有効化する前に対象版で同じ差が再現するか確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,4 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assert property (@(posedge clk) disable iff (!rst_n) a |-> b ##1 c);
+  assert property (@(posedge clk) disable iff (!rst_n) a |-> b);
+  assert property (@(posedge clk) disable iff (!rst_n) a |=> c);
 endmodule
```

## 検出範囲と根拠

明示した単一信号の `disable iff` またはその論理否定と、早い判定が可能な一部の列、範囲、`first_match`、`if` と `nexttime` の組み合わせを扱います。カバーは早く成立できる範囲に限ります。実行版やリセット波形を自動判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `disableSignal` | `"rst_n"` |
| `earlyOffset` | `0` |
| `kind` | `"assert"` |
| `lastOffset` | `1` |
| `shape` | `"requiredSequence"` |
| `svlang` | `"6c25f24"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.12、16.14 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_formal.cpp) · [回帰試験](../../../tests/test_sva_formal.py)

---

[← KL-SVA-011](KL-SVA-011.md) · [索引](README.md) · [KL-COV-001 →](KL-COV-001.md)
