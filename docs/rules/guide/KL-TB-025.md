# KL-TB-025　ストリームで空のハンドルを飛ばす影響

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

ストリーミング連結では `null` のハンドルはビットを出しません。各 8 ビットの 3 要素を想定しても、中央が空なら実際のデータは 16 ビットになります。

![空きを飛ばす → p&#91;0&#93; は 8 bit → p&#91;1&#93; は 0 bit → 合計 16 bit。全要素を生成 → p&#91;0&#93; は 8 bit → p&#91;1&#93; は 8 bit → 合計 24 bit。どちらの行でも p&#91;2&#93; は 8 ビットを出します。](figures/KL-TB-025.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class packet;
    bit [7:0] data;
  endclass
  packet p[3];
  bit [23:0] word;
  initial begin
    p[0] = new;
    p[1] = null;
    p[2] = new;
    word = {>>{p}};
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-025 --lang ja demo.sv
```

**11 行 16 列** に `KL-TB-025` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 固定幅で交換する | 空きに対応するオブジェクトを生成し、必要な予約値で初期化します。 |
| 存在する要素だけを送る | 有効な要素数と順序を伝え、受信側の幅や位置の解釈も合わせます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -6,7 +6,7 @@
   bit [23:0] word;
   initial begin
     p[0] = new;
-    p[1] = null;
+    p[1] = new;
     p[2] = new;
     word = {>>{p}};
   end
```

## 検出範囲と根拠

同じ直列ブロックで生成・空きが分かるクラスハンドルと固定配列を対象にします。途中でユーザー定義の手続きが呼ばれると、そこまでの要素の状態は引き継ぎません。データと空きが混在し、出力が全要素分の幅なら助言します。定数の `with` 範囲を扱い、動的な要素幅や有効分だけの出力は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `missingIndex` | `1` |
| `streamWidth` | `16` |
| `targetWidth` | `24` |
| `variable` | `"p"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.14.1、11.4.14.4 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_stream.cpp) · [回帰試験](../../../tests/test_verify_tb.py)

---

[← KL-TB-024](KL-TB-024.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
