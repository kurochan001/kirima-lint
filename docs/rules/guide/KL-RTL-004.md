# KL-RTL-004　初期値と専用プロセスの書き込み

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

宣言の `= 0` は初期化です。その後 `always_ff` が値を更新しても、リセット入力が変化しただけで宣言が再実行されることはありません。起動時に一度だけ成立する条件と、運転中も使う復帰条件を分けて考えます。

![同期リセットで最初の 0 を得るには、rst が有効なクロックが必要。初期値あり → 宣言で q = 0 → rst = 1, d = 1 → clk ↑ で q = 1。同期リセット → 初期は q = X → rst = 1, d = 1 → clk ↑ で q = 0。](figures/KL-RTL-004.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst, d, output logic q = 0);
  always_ff @(posedge clk) q <= d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-004 demo.sv
```

**1 行 51 列** に `KL-RTL-004` が 1 件（`advice`、終了値 `0`）。関連位置はAlwaysFF（2 行 28 列）、宣言時の初期化（1 行 55 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| リセットで既知値に戻す | 対照例は同期リセットです。`rst` が有効なクロックが必要で、最初のエッジより前の値は宣言初期化と異なります。 |
| 電源投入時だけの初期値を使う | デバイスが初期値を反映する条件を記録します。組み合わせ出力なら初期値に頼らず全経路で値を決めます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
-module demo(input logic clk, rst, d, output logic q = 0);
-  always_ff @(posedge clk) q <= d;
+module demo(input logic clk, rst, d, output logic q);
+  always_ff @(posedge clk) q <= rst ? 1'b0 : d;
 endmodule
```

**確認方法**　最初のクロックより前、リセットをかけたエッジ、解除後の最初のエッジの 3 点で下流が読む値を確認します。

## 検出範囲と根拠

- **検出条件**　初期値のある整数変数や出力変数を `always_ff`、`always_comb`、`always_latch` でも書く形。`drivers` がプロセスの種類を示します。
- **対象外・限界**　連続代入との競合は元の診断を参照します。初期値が対象ハードウェアに実装されるかは判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 書き込むプロセス | `drivers` | `["AlwaysFF"]` |
| 対象の変数 | `variable` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6、9.2.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-002　変数の宣言時初期化と連続代入](KL-RTL-002.md) · [KL-RTL-013　非同期リセットで一部のレジスタだけを初期化](KL-RTL-013.md) · [KL-RTL-026　非同期リセット分岐で可変信号を取り込む](KL-RTL-026.md)

---

[← KL-RTL-003](KL-RTL-003.md) · [索引](README.md) · [KL-RTL-005 →](KL-RTL-005.md)
