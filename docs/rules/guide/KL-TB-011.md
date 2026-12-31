# KL-TB-011　連想配列のキーが走査時に縮小

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

`first`、`last`、`next`、`prev` にキー型より狭い整数を渡すと、切り詰めを示す −1 も真になります。1000 の下位 8 ビットは 232 です。

![8 bit 変数 → キー 1000 → 戻り値 −1 → 232 で分岐。int 変数 → キー 1000 → 戻り値 1 → 1000 で分岐。どちらも if の真の分岐へ進むため、戻り値の違いが隠れます。](figures/KL-TB-011.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  int items[int];
  bit [7:0] key;
  initial begin
    items[1000] = 5;
    if (items.first(key)) $display("key %0d", key);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-011 --lang ja demo.sv
```

**6 行 21 列** に `KL-TB-011` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべてのキーを走査する | 連想配列と同じ添字型の変数を渡します。 |
| 幅の不足を検査する | 戻り値を int に保存し、1、0、−1 を区別します。切り詰めたキーの再利用にも注意します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module m;
   int items[int];
-  bit [7:0] key;
+  int key;
   initial begin
     items[1000] = 5;
     if (items.first(key)) $display("key %0d", key);
```

## 検出範囲と根拠

if・while・do while・for の条件全体が直接の呼び出し、またはその論理否定の場合に限ります。戻り値を保存する形、明示比較、幅が十分な変数は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argumentWidth` | `8` |
| `indexWidth` | `32` |
| `method` | `"first"` |
| `truncatedStatus` | `-1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.9.8 節 · [実装](../../../src/array_pitfalls.cpp) · [回帰試験](../../../tests/test_array_pitfalls.py)

---

[← KL-TB-010](KL-TB-010.md) · [索引](README.md) · [KL-TB-012 →](KL-TB-012.md)
