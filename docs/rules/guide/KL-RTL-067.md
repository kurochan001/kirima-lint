# KL-RTL-067　型のないパラメーターに入れた '1

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`rtl` · `--check` · **助言**

`'1` は代入先の幅に合わせて全ビットを 1 にします。型も範囲もないパラメーターには合わせる幅がなく、1 ビットの 1 になります。広い式で使っても、上位は 0 のままです。

![型なし → MASK = '1 → 式では 01 → A5 → 01。8 ビット → MASK = '1 → 式では FF → A5 → A5。16 進表記。マスクの幅を宣言で決めると、どのツールでも同じ値になります](figures/KL-RTL-067.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] data, output logic [7:0] y);
  parameter MASK = '1;
  assign y = data & MASK;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-067 --lang ja demo.sv
```

**3 行 21 列** に `KL-RTL-067` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべてのビットを 1 にする | パラメーターに型か範囲を付けます。上書きする値も同じ幅に変換されます。 |
| 幅の異なる場所で使う | パラメーターを使わず、代入する場所に `'1` を直接書きます。 |
| 1 ビットのフラグとして使う | `parameter logic` または `parameter bit` と書いて意図を示します。広い式で使う箇所は引き続き確認が必要です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic [7:0] data, output logic [7:0] y);
-  parameter MASK = '1;
+  parameter logic [7:0] MASK = '1;
   assign y = data & MASK;
 endmodule
```

## 検出範囲と根拠

型、範囲、符号指定のどれもないパラメーターの値が `'1`、`'x`、`'z` で、1 ビットより広い式や代入先で使う箇所を調べます。拡張しても変わらない `'0`、1 ビットのまま使う箇所、複製 `{8{P}}` は除きます。

規格の 6.20.2 には、サイズのない値を 32 ビット以上にするとも読める項目があります。kirimasim-tests でも[解釈が分かれる箇所](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/interpretation-splits.md)として記録しています。どちらの読み方でも、32 ビットを超える場所では全ビットが 1 になりません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `literal` | `"'1"` |
| `parameter` | `"MASK"` |
| `parameterWidth` | `1` |
| `targetWidth` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.7.1、6.20.2 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_rtl.cpp) · [回帰試験](../../../tests/test_suite_rtl.py)

---

[← KL-RTL-066](KL-RTL-066.md) · [索引](README.md) · [KL-RTL-068 →](KL-RTL-068.md)
