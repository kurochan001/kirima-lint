# KL-RTL-068　Icarus Verilog が誤計算する RTL の形

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`rtl` · `--check` · **助言**

Icarus Verilog 13.0 は、一部の記述をエラーなしで受理し、規格と異なる値を計算しました。配列要素の複合代入では、負の値が大きな正の値に変わります。

![複合代入 → y[1] = -8 → y[1] >>>= 1 → y[1] = 124。通常の代入 → y[1] = -8 → y[1] >>> 1 → y[1] = -4。Icarus Verilog 13.0 での実行結果です。規格上は、どちらも -4 です](figures/KL-RTL-068.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic signed [7:0] a, b, output logic signed [7:0] y [2]);
  always_comb begin
    y[0] = a;
    y[1] = b;
    y[1] >>>= 1;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-068 --lang ja demo.sv
```

**5 行 5 列** に `KL-RTL-068` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Icarus Verilog で実行する | `a = a >>> 1` の形か、全次元を並べた宣言に書き換えます。 |
| 別のツールだけで使う | この規則を選びません。Icarus Verilog の版を更新したら、同じ例で結果を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,6 +2,6 @@
   always_comb begin
     y[0] = a;
     y[1] = b;
-    y[1] >>>= 1;
+    y[1] = y[1] >>> 1;
   end
 endmodule
```

## 検出範囲と根拠

実測した次の形だけを調べます。版は自動判別しません。

| `form` | 対象の形 | 観測した結果 |
|---|---|---|
| `signedElementUpdate` | 符号付きの配列要素、パック構造体のメンバー、クラスのプロパティに対する `>>>=`、`/=`、`%=` | 符号なしとして計算する。`+=`、`*=`、`<<<=` は正しい |
| `typedefDimensions` | 配列の typedef を要素とする配列で、二つの範囲が異なる宣言 | 二つの次元が入れ替わり、宣言範囲内の要素が X になる |

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"signedElementUpdate"` |
| `tool` | `"Icarus Verilog"` |
| `versions` | `"13.0"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.4、11.4.1、11.8.1 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_tools.cpp) · [回帰試験](../../../tests/test_suite_tools.py)

---

[← KL-RTL-067](KL-RTL-067.md) · [索引](README.md) · [KL-RTL-069 →](KL-RTL-069.md)
