# KL-RTL-069　Verilator が誤計算する RTL の形

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`rtl` · `--check` · **助言**

Verilator 5.052 と 5.054 は、一部の記述をエラーなしで受理し、規格と異なる値を計算しました。サイズのない大きな 10 進数は、広い代入先で負の値として符号拡張されます。

![サイズなし → 3000000000 → 32 ビットで負 → FFFFFFFF_B2D05E00。サイズあり → 64'd3000000000 → 64 ビットで正 → 00000000_B2D05E00。右端は Verilator 5.054 での limit の値です（16 進表記）](figures/KL-RTL-069.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(output logic [63:0] limit);
  assign limit = 3000000000;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-069 --lang ja demo.sv
```

**2 行 18 列** に `KL-RTL-069` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Verilator で実行する | `64'd` のように、代入先に合うサイズを書きます。ストリームはスライスの倍数の幅にそろえます。 |
| 別のツールだけで使う | この規則を選びません。Verilator の版を更新したら、同じ例で結果を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(output logic [63:0] limit);
-  assign limit = 3000000000;
+  assign limit = 64'd3000000000;
 endmodule
```

## 検出範囲と根拠

実測した次の形だけを調べます。版は自動判別しません。

| `form` | 対象の形 | 観測した結果 |
|---|---|---|
| `largeDecimal` | 2147483647 を超えるサイズなしの 10 進数を、リテラルより広い整数または実数に変換する | 32 ビットの負の値として符号拡張する。32 ビットの代入先では正しい |
| `partialSliceUnpack` | 左辺の `{<<N{…}}` で、全体の幅が N の倍数ではない | 展開ではなく連結の並べ替えを適用し、ビット順が変わる |

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"largeDecimal"` |
| `tool` | `"Verilator"` |
| `versions` | `"5.052, 5.054"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.7.1、11.4.14.3 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_tools.cpp) · [回帰試験](../../../tests/test_suite_tools.py)

---

[← KL-RTL-068](KL-RTL-068.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
