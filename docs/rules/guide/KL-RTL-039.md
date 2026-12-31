# KL-RTL-039　ストライドより 1 ビット短い比較

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

16 ビットごとの行番号を 15 ビットだけ比較すると、`16'h0000` と `16'h8000` を同じ行と判定します。行ヒット判定でこの差を見落とすと、必要な行の切り替えを省く可能性があります。

![15 ビット比較 → 0000 と 8000 → 下位 15 ビットは同じ → 一致。16 ビット比較 → 0000 と 8000 → ビット 15 が違う → 不一致。数値は 16 進表記です。比較幅と次の要素までの間隔を照合します。](figures/KL-RTL-039.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [31:0] a, b, input int unsigned i, j, output logic hit);
  assign hit = a[16*i +: 15] == b[16*j +: 15];
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-039 --lang ja demo.sv
```

**2 行 26 列** に `KL-RTL-039` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 全ビットが行番号 | 対照例のようにストライドと同じ幅にし、最上位だけ違う行の連続アクセスを試します。 |
| 上位に管理ビットがある | 比較対象外のビットとその用途を明示します。単純に幅を広げると管理ビットも比較に入ります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [31:0] a, b, input int unsigned i, j, output logic hit);
-  assign hit = a[16*i +: 15] == b[16*j +: 15];
+  assign hit = a[16*i +: 16] == b[16*j +: 16];
 endmodule
```

## 検出範囲と根拠

符号なしの降順バスで、下限が 0 かつ幅がストライドの倍数のものが対象です。両辺の `+:` が同じ間隔で、幅がその間隔より 1 ビットだけ短い等値・不等値比較を調べます。基点は添字と定数の積に限ります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `comparedWidth` | `15` |
| `left` | `"a"` |
| `omittedOffset` | `15` |
| `right` | `"b"` |
| `stride` | `16` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.5 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_slices.cpp) · [回帰試験](../../../tests/test_ddr_slices.py)

---

[← KL-RTL-038](KL-RTL-038.md) · [索引](README.md) · [KL-RTL-040 →](KL-RTL-040.md)
