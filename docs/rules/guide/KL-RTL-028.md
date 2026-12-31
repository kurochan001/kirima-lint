# KL-RTL-028　ベクタのビット反転を if で判定

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **警告**

`flags=8'h01` なら `~flags` は `8'hfe` です。0 以外なので分岐は真です。`!flags` は入力が既に非ゼロなので偽になります。全 0 と全 1 だけで試すと、この差を見落とします。

![反転後は 1 の桁が残るので真。元が非ゼロなので !flags は偽。](figures/KL-RTL-028.svg)

既知値だけでも、部分的にビットが立ったときに差が出ます。

| `flags` | `~flags` | `if (~flags)` | `if (!flags)` | `if (!(&flags))` |
|---|---|---|---|---|
| `8'h00` | `8'hff` | 真 | 真 | 真 |
| `8'h01` | `8'hfe` | 真 | **偽** | 真 |
| `8'hff` | `8'h00` | 偽 | 偽 | 偽 |

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] flags, output logic active);
  always_comb begin
    if (~flags) active = 1'b1;
    else active = 1'b0;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-028 demo.sv
```

**3 行 9 列** に `KL-RTL-028` が 1 件（`warning`、終了値 `1`）。関連位置はベクタの宣言（1 行 31 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 何も立っていないときだけ真 | 対照例の `!flags` または `flags == '0` を使います。X/Z を許す期間の分岐も決めます。 |
| すべては立っていないときに真 | `!(&flags)` とすると全ビットの AND を否定する意図が明確です。ビットごとのマスクが必要なら多ビットのまま保持します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   always_comb begin
-    if (~flags) active = 1'b1;
+    if (!flags) active = 1'b1;
     else active = 1'b0;
```

**確認方法**　`00`、`01`、`ff` の 3 種類で真偽を照合し、さらに未知ビットと既知の 0 が混在した入力を確認します。

## 検出範囲と根拠

- **検出条件**　`if` の条件全体が複数ビットの単純な信号の `~`。同位置の `int-bool-conv` を統合し、元の警告を `originalDiagnostics` に保持します。
- **対象外・限界**　1 ビットの反転、論理否定、明示した比較。追加検査を無効にしても元の警告が残ることがあります。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 対象信号 | `signal` | `flags` |
| 信号幅 | `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-006　選択信号が X のときの if と条件演算子](KL-RTL-006.md) · [KL-RTL-029　X/Z を含む定数との論理等値比較](KL-RTL-029.md)

---

[← KL-RTL-027](KL-RTL-027.md) · [索引](README.md) · [KL-RTL-029 →](KL-RTL-029.md)
