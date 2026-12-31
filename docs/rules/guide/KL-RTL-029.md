# KL-RTL-029　X/Z を含む定数との論理等値比較

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **助言**

`d` が X でも `d == 1'bx` の結果は X です。`if` は真と扱わないため、例では `unknown_bit` は 0 になります。多ビットの `!=` では他の既知ビットの不一致だけで真と決まる場合もあります。

![X を含む論理等値の結果 X では、if の真側には進まない。論理等値 → d = X → d == 1'bx → X → else 側で 0。ケース等値 → d = X → d === 1'bx → 1 → 真側で 1。](figures/KL-RTL-029.svg)

表の X は演算結果が未知であることを表します。`if` の真側を選ぶのは 1 の場合だけです。

| `d` | `d == 1'bx` | `d === 1'bx` | `$isunknown(d)` |
|---|---|---|---|
| 0 | X | 0 | 0 |
| 1 | X | 0 | 0 |
| X | X | **1** | 1 |
| Z | X | 0 | **1** |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic d, output logic unknown_bit);
  always_comb begin
    if (d == 1'bx) unknown_bit = 1'b1;
    else unknown_bit = 1'b0;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-029 demo.sv
```

**3 行 11 列** に `KL-RTL-029` が 1 件（`advice`、終了値 `0`）。関連位置はX/Z を含む定数（3 行 14 列）、比較する信号の宣言（1 行 25 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| X と Z を区別する | 対照例の `=== 1'bx` は X だけを検出し、Z なら偽です。完全一致を検査するテストで使い分けます。 |
| どこかに X または Z がある | 検証用には `$isunknown(d)` を検討します。実回路で無効状態を表したいなら有効ビットなどの符号化を設計します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   always_comb begin
-    if (d == 1'bx) unknown_bit = 1'b1;
+    if (d === 1'bx) unknown_bit = 1'b1;
     else unknown_bit = 1'b0;
```

**確認方法**　0、1、X、Z それぞれに許す分岐を書き出し、意図しない未知値が通常の制御に紛れないか確認します。

## 検出範囲と根拠

- **検出条件**　`if` の条件全体が信号と X/Z を含むリテラルの `==` または `!=`。`operator` で演算を確認できます。
- **対象外・限界**　ケース等値、未知値検査関数、複合条件。未知値の発生源や対象技術での実装可能性は判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 演算子 | `operator` | `==` |
| 対象信号 | `signal` | `d` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-006　選択信号が X のときの if と条件演算子](KL-RTL-006.md) · [KL-RTL-028　ベクタのビット反転を if で判定](KL-RTL-028.md) · [KL-TB-001　未知値で不一致を見逃す比較](KL-TB-001.md)

---

[← KL-RTL-028](KL-RTL-028.md) · [索引](README.md) · [KL-RTL-030 →](KL-RTL-030.md)
