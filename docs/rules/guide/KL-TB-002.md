# KL-TB-002　exists() の 1 ビット相当の結果を長く表示

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · 既定 · **助言**

連想配列の `exists(3)` はキー 3 の有無を返します。意味は 0 または 1 でも返り値の型は `int` です。既定の `%b` はこの例で 32 桁になり、列のずれやログの読みにくさにつながります。

![キーが存在する例。返り値は int のまま、表示の桁数を変える。既定幅 %b → exists(3) → 1 → 先頭に 0 が 31 個 → 計 32 桁。最小幅 %0b → exists(3) → 1 → 先頭の 0 を省略 → 計 1 桁。](figures/KL-TB-002.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int cache[int];
  initial $display("%b", cache.exists(3));
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja demo.sv
```

**3 行 26 列** に `KL-TB-002` が 1 件（`advice`、終了値 `0`）。関連位置は書式指定子（3 行 21 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 有無を短く表示する | 対照例の `%0b` は必要な桁数で表示するため、この呼び出しなら 0 か 1 の 1 桁です。一般の整数を 1 ビットに切り詰める指定ではありません。 |
| 位置で読む固定形式 | 既定幅を維持するか必要な桁数と区切りを明示します。書式を変更する前に集計スクリプトの列位置も確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   int cache[int];
-  initial $display("%b", cache.exists(3));
+  initial $display("%0b", cache.exists(3));
 endmodule
```

**確認方法**　キーが存在しない場合と、値 0 を格納したキーが存在する場合を区別します。格納した内容の真偽と存在判定は別です。

## 検出範囲と根拠

- **検出条件**　`$display`、`$write`、`$fdisplay`、`$fwrite`、`$sformatf` のリテラル書式で、連想配列の `exists()` を既定幅の `%b` に直接渡す形です。
- **対象外・限界**　ユーザー定義の同名メソッド、明示した表示幅、既に 1 ビットへ変換した引数、実行時に決まる書式。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 既定の表示桁数 | `defaultWidth` | `32` |
| 書式 | `format` | `%b` |
| 戻り値の型 | `returnType` | `int` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.9、21 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#formats) · [実装](../../../src/format.cpp) · [回帰試験](../../../tests/test_tb.py)

## 関連規則

[KL-TB-003　長さの異なる文字列を条件演算で表示](KL-TB-003.md) · [KL-TB-001　未知値で不一致を見逃す比較](KL-TB-001.md)

---

[← KL-TB-001](KL-TB-001.md) · [索引](README.md) · [KL-TB-003 →](KL-TB-003.md)
