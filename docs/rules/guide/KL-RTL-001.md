# KL-RTL-001　部分選択で符号を失った算術右シフト

[全 50 規則](README.md) · [用語](README.md#glossary) · [RTL の既定検査](README.md#rtl)　／　`rtl` · 既定 · **警告**

`x` が符号付きでも、`x[7:0]` は符号なしの 8 ビットです。`>>>` の左オペランドが符号なしなら空いた桁に 0 が入ります。下位バイトが `8'h80` のとき、128 を半分にした 64 と、−128 を半分にした −64 では結果のビット列が変わります。

![下位 8 ビットが 80 のとき、符号なしでの右シフトは 40、先に符号付きにすると c0（16 進）。](../../images/signed-shift.ja.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic signed [15:0] x, output logic [7:0] q);
  assign q = x[7:0] >>> 1;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja demo.sv
```

**2 行 14 列** に `KL-RTL-001` が 1 件（`warning`、終了値 `1`）。関連位置は符号なしの部分選択（2 行 14 列）、符号付きの宣言（1 行 39 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 下位 8 ビットを独立した符号付き数と扱う | 選択直後に `$signed` を適用します。対照例の外側の `$unsigned` は結果を出力の型に合わせます。シフト後だけ符号を変えても、既に入った 0 は戻りません。 |
| ビット列を右へ詰める | `>>` でゼロ埋めを明示します。元の 16 ビットの符号を使う仕様なら、切り出す前にシフトする案も別に検討します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic signed [15:0] x, output logic [7:0] q);
-  assign q = x[7:0] >>> 1;
+  assign q = $unsigned($signed(x[7:0]) >>> 1);
 endmodule
```

**確認方法**　`x = 16'h0080` と `16'hff80` の期待値を書き出します。下位バイトだけを解釈する仕様なら、上位バイトが変わっても結果は同じです。

## 検出範囲と根拠

- **検出条件**　符号付き整数の部分選択を、実効型が符号なしのまま `>>>` に渡す式。`sourceType` と `selectedType` を見比べます。同じ演算の `unsigned-arith-shift` は 1 件にまとめます。
- **対象外・限界**　元が符号なしの式、シフト前に符号付きに変換した式、論理右シフト `>>`。元の診断だけが出ることもあります。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 演算時の型 | `effectiveType` | `logic[7:0]` |
| 入力例 | `example.input` | `8'h80` |
| 演算結果 | `example.result` | `8'h40` |
| 符号付きにした結果 | `example.signedResult` | `8'hc0` |
| 演算子 | `operator` | `>>>` |
| 選択後の型 | `selectedType` | `logic[7:0]` |
| 宣言時の型 | `sourceType` | `logic signed[15:0]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、11.5.1、11.8 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#kl-rtl-001) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_cli.py)

## 関連規則

[KL-RTL-008　packed ベクタの添字方向の違い](KL-RTL-008.md) · [KL-RTL-011　比較定数の暗黙の幅拡張](KL-RTL-011.md)

---

[索引](README.md) · [KL-RTL-002 →](KL-RTL-002.md)
