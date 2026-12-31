# KL-RTL-049　同幅ポート接続で上位をゼロに置換

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

8 ビット同士の接続で下位 4 ビットだけを残し、上位をゼロで埋めています。連結後の幅は 8 ビットなので、接続幅の一致だけを調べても情報の欠落はわかりません。

![ゼロで埋める → cycles = 90 → 下位 4 ビットは 0 → count = 00。直接接続 → cycles = 90 → 8 ビットすべて → count = 90。値は 16 進表記です。両方とも接続幅は 8 ビットです。](figures/KL-RTL-049.svg)

## 検出例

`demo.sv`

```systemverilog
module demo_sink(input logic [7:0] count);
endmodule
module demo(input logic [7:0] cycles);
  demo_sink u(.count({4'd0, cycles[3:0]}));
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-049 --lang ja demo.sv
```

**4 行 22 列** に `KL-RTL-049` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 全幅のカウンタを渡す | 対照例では元の信号を渡します。上位 1 ビットだけを立てて接続先で観測します。 |
| 低い桁だけを使う | 必要なビット数を確認します。折り返しが許される用途かどうかも調べます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo_sink(input logic [7:0] count);
 endmodule
 module demo(input logic [7:0] cycles);
-  demo_sink u(.count({4'd0, cycles[3:0]}));
+  demo_sink u(.count(cycles));
 endmodule
```

## 検出範囲と根拠

降順で下限 0 の符号なし入力ポートと、元の信号の幅が同じとき、上位ゼロと下位範囲の 2 要素の連結を調べます。元から狭い値のゼロ拡張やインスタンス配列は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `keptWidth` | `4` |
| `port` | `"count"` |
| `source` | `"cycles"` |
| `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 23.3 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_readback.cpp) · [回帰試験](../../../tests/test_template_readback.py)

---

[← KL-RTL-048](KL-RTL-048.md) · [索引](README.md) · [KL-RTL-050 →](KL-RTL-050.md)
