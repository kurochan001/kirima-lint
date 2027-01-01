# KL-RTL-056　選択結果を読み返す 2 つの always_comb

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`rtl` · `--check` · **助言**

`redirect` を作る処理が `vector` を読み、別の処理が `redirect` で `vector` を選びます。後者が既定値の後で別の値を上書きすると、kirimasim 0.7.5 の VM で同じ時刻に評価が繰り返された再現例があります。

![既定＋上書き の場合は redirect = 1 → vector = base → vector = alt。if / else の場合は redirect = 1 → vector = alt → なし。base と alt が異なる例です。最終値が同じでも途中で書き込む回数が違います。](figures/KL-RTL-056.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic delegate, trace_en,
            input logic [15:0] base, alt,
            output logic [15:0] vector, trace_addr);
  logic redirect;
  always_comb begin
    redirect = 1'b0;
    if (delegate) redirect = 1'b1;
    trace_addr = '0;
    if (trace_en) trace_addr = vector;
  end
  always_comb begin
    vector = base;
    if (redirect) vector = alt;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-056 --lang ja demo.sv
```

**13 行 19 列** に `KL-RTL-056` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 対象の VM で再現を避ける | `if/else` の各経路で選択結果を 1 回だけ書きます。入力が同値と異値の両方で、保存した値も照合します。 |
| 他の環境で既定代入を維持する | 対象版に限定した助言です。信号の組み合わせループや言語規格違反をこの結果だけで判断しないでください。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -9,7 +9,7 @@
     if (trace_en) trace_addr = vector;
   end
   always_comb begin
-    vector = base;
     if (redirect) vector = alt;
+    else vector = base;
   end
 endmodule
```

## 検出範囲と根拠

同じモジュール直下の 2 つの `always_comb` を調べます。1 ビットの選択信号を定数で設定し、結果を別の変数に読み出す処理と、全体への既定代入を条件付きで上書きする処理が対になる形を扱います。動的な収束は判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `consumer` | `"trace_addr"` |
| `selected` | `"vector"` |
| `selector` | `"redirect"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2、10.4.1 節 · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_vector.cpp) · [回帰試験](../../../tests/test_soc_vector.py)

---

[← KL-RTL-055](KL-RTL-055.md) · [索引](README.md) · [KL-RTL-057 →](KL-RTL-057.md)
