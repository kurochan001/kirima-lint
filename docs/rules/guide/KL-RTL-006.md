# KL-RTL-006　選択信号が X のときの if と条件演算子

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

1 ビットの `s` が X や Z のとき、`if (s)` は `else` 側へ進みます。`s ? a : b` は両候補をビットごとに照合します。`a=1, b=0` なら結果は X ですが、`a=b=1` なら 1 のままです。

![候補が異なるビットで結果が分かれる。両候補が 1 ならどちらも 1。if ／ else → s = X → else の b を選択 → q = 0。条件演算子 → s = X → a = 1 と b = 0 → q = X。](figures/KL-RTL-006.svg)

`s` 以外も変えると、選択信号の X が結果に残る条件を切り分けられます。

| `s` | `a` | `b` | `if/else` | `s ? a : b` |
|---|---|---|---|---|
| 0 | 1 | 0 | 0 | 0 |
| 1 | 1 | 0 | 1 | 1 |
| X または Z | 1 | 0 | 0 | X |
| X または Z | 1 | 1 | 1 | 1 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic s, a, b, output logic q);
  always_comb if (s) q = a; else q = b;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-006 demo.sv
```

**2 行 19 列** に `KL-RTL-006` が 1 件（`advice`、終了値 `0`）。関連位置は真の分岐（2 行 26 列）、偽の分岐（2 行 38 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 不確かな選択を伝えたい | 対照例の `?:` を検討します。一致したビットは残るため、出力だけでは選択信号の異常を常に発見できません。 |
| 既定側への分岐を優先する | `else` の選択を仕様に記録します。選択信号が既知でなければならない期間には、別途 `$isunknown(s)` を使って監視します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic s, a, b, output logic q);
-  always_comb if (s) q = a; else q = b;
+  always_comb q = s ? a : b;
 endmodule
```

**確認方法**　`s` を 0、1、X、Z とし、それぞれで候補が一致する場合と異なる場合の期待値を決めます。

## 検出範囲と根拠

- **検出条件**　`always_comb` 本体が、1 ビットの 4 値信号で異なる 2 信号を同じ変数へ選ぶ単純な `if/else`。`example` は差が出る値の一例です。
- **対象外・限界**　2 値の条件、両方が同じ信号、条件演算子。例に示した X が実際に到達するかは調べません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 選択信号の例 | `example.condition` | `1'bx` |
| 偽側の値 | `example.falseValue` | `0` |
| if の結果 | `example.ifResult` | `0` |
| 条件演算子の結果 | `example.mergedBit` | `1'bx` |
| 真側の値 | `example.trueValue` | `1` |
| 偽側の信号 | `falseSignal` | `b` |
| 選択信号 | `selector` | `s` |
| 代入先 | `target` | `q` |
| 真側の信号 | `trueSignal` | `a` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-029　X/Z を含む定数との論理等値比較](KL-RTL-029.md) · [KL-TB-001　未知値で不一致を見逃す比較](KL-TB-001.md)

---

[← KL-RTL-005](KL-RTL-005.md) · [索引](README.md) · [KL-RTL-007 →](KL-RTL-007.md)
