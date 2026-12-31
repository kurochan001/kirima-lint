# KL-RTL-048　読み出しの一つだけに上位マスク

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

読み出しデータは 8 ビットですが、`b` を選ぶと上位 4 ビットが 0 になります。カウンタが 15 までの試験では、16 になったときの読み出し異常に気付きません。

![マスクあり → b = A5 → 0F との AND → 読み値 05。全幅で読む → b = A5 → 8 ビットを転送 → 読み値 A5。値は 16 進表記です。上位 4 ビットを変えたときの読み値を比べます。](figures/KL-RTL-048.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic sa, sb, sc, input logic [7:0] a, b, c, output logic [7:0] data);
  always_comb begin
    data = '0;
    if (sa) data = a;
    if (sb) data = b & 8'h0f;
    if (sc) data = c;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-048 --lang ja demo.sv
```

**5 行 24 列** に `KL-RTL-048` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 統計値を全幅で読む | 対照例のように入力を直接渡します。上位ビットが 1 の値を格納し、ソフトウェア側の読み出しまで照合します。 |
| 上位は予約ビット | マスクの範囲とレジスタ仕様を照合し、予約値が保証されることを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   always_comb begin
     data = '0;
     if (sa) data = a;
-    if (sb) data = b & 8'h0f;
+    if (sb) data = b;
     if (sc) data = c;
   end
 endmodule
```

## 検出範囲と根拠

`always_comb` でゼロを初期値にし、独立した 1 ビットの条件で同じ幅の入力を選ぶ形を調べます。全幅の入力を直接選ぶ例が 2 つ以上あり、下位の連続ビットだけを残す定数マスクが 1 つのときが対象です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `destination` | `"data"` |
| `keptWidth` | `4` |
| `selector` | `"sb"` |
| `source` | `"b"` |
| `unmaskedPeers` | `2` |
| `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_readback.cpp) · [回帰試験](../../../tests/test_template_readback.py)

---

[← KL-RTL-047](KL-RTL-047.md) · [索引](README.md) · [KL-RTL-049 →](KL-RTL-049.md)
