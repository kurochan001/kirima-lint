# KL-RTL-014　条件付き代入を飛ばした経路での読み出し

[全 50 規則](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check`（実験） · **助言**

`en=0` だと `y=d` を飛ばします。続く `y = y ^ mask` は必ず実行されますが、右辺の `y` は今回まだ書かれていません。最終的に全経路で左辺を更新しても、計算途中の古い値への依存は残ります。

![en = 0、mask = 1。既定値を入れる位置で結果が変わる。先に 0 → y = 0 → y = d を飛ばす → y = 0 XOR 1 = 1。else で 0 → en = 0 → XOR を飛ばす → y = 0。](figures/KL-RTL-014.svg)

## 検出例

`demo.sv`

```systemverilog
module branch(input logic en, d, mask, output logic y);
  always_comb begin
    if (en) y = d;
    y = y ^ mask;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-014 demo.sv
```

**4 行 9 列** に `KL-RTL-014` が 1 件（`advice`、終了値 `0`）。関連位置は分岐条件（3 行 9 列）、実行しない代入（3 行 13 列）、この経路で最初の代入（4 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 無効時はマスクを出す | 対照例の先頭で `y=0` とすると、無効時にも XOR が実行され、結果は `mask` になります。 |
| 無効時は常に 0 | `if (en) y = d ^ mask; else y = 0;` のように演算を有効な経路へ移します。既定値を置く位置で意味が変わります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,2 +2,3 @@
   always_comb begin
+    y = 1'b0;
     if (en) y = d;
```

**確認方法**　`en=0, mask=1` として、直前の `y` が 0 と 1 の場合を比較します。両方とも期待する値に落ち着くかが判断点です。

## 検出範囲と根拠

- **検出条件**　`always_comb` 冒頭の単純な 1 ビット条件、`else` なしの全体代入、その後の直列な代入を追います。名前、整数、ビット演算からなる右辺の最初の該当参照を示します。
- **対象外・限界**　先行する既定代入、複雑な分岐、関数、部分代入。最終代入も欠ける場合は元のラッチ診断を確認します。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| プロセスの種類 | `process` | `always_comb` |
| 選択信号 | `selector` | `en` |
| 代入を飛ばす値 | `selectorValue` | `1'b0` |
| 対象の変数 | `variable` | `y` |

この規則は実験中です。単純な記述に範囲を絞っており、対象外の経路は個別に確認してください。

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2、10.4、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#experiments) · [実装](../../../src/optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-003　暗黙の感度リストと代入漏れ](KL-RTL-003.md) · [KL-RTL-005　組み合わせ処理で自分の更新前の値を読む](KL-RTL-005.md)

---

[← KL-RTL-013](KL-RTL-013.md) · [索引](README.md) · [KL-RTL-015 →](KL-RTL-015.md)
