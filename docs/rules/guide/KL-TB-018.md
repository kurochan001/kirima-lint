# KL-TB-018　DPI-C のオープン配列に渡すスライス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`tb` · `--check` · **助言**

テンプレートが固定した kirimasim 0.7.4 では、固定長配列から切り出した範囲を DPI-C のオープン配列に直接渡すと拒否されます。特定バージョン向けの互換性検査です。

![直接渡す → 4 要素の配列 → 0〜2 を切り出す → 0.7.4 では拒否。コピー後に渡す → 3 要素の一時配列 → 全体を渡す → スライスを回避。例では入力引数を扱います。出力や入出力引数には書き戻しの検討が必要です。](figures/KL-TB-018.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  import "DPI-C" function int probe(input byte data[]);
  byte values[4];
  initial $display("%d", probe(values[0:2]));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-018 --lang ja demo.sv
```

**4 行 32 列** に `KL-TB-018` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 0.7.4 で動かす | 対照例では一時配列にコピーして全体を渡します。要素数、添字の向き、C 側が参照する上下限を確認します。 |
| ほかのバージョンを使う | 対象版で同じ入力を試し、問題がなければこの規則を有効化する必要はありません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,9 @@
 module demo;
   import "DPI-C" function int probe(input byte data[]);
   byte values[4];
-  initial $display("%d", probe(values[0:2]));
+  byte part[3];
+  initial begin
+    part = values[0:2];
+    $display("%d", probe(part));
+  end
 endmodule
```

## 検出範囲と根拠

`import "DPI-C"` の入力オープン配列に、整数要素を持つ固定長の非パック配列の範囲を直接渡す呼び出しを調べます。通常の SystemVerilog 関数、配列全体、動的配列やキュー全体は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `argument` | `1` |
| `formal` | `"data"` |
| `subroutine` | `"probe"` |
| `target` | `"kirimasim 0.7.4"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 35.5.6.1 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_dpi.cpp) · [回帰試験](../../../tests/test_template_dpi.py)

---

[← KL-TB-017](KL-TB-017.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
