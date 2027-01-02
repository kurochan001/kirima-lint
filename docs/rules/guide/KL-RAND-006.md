# KL-RAND-006　同名の乱数変数で外れる基底クラスの制約

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`big_packet` は、継承した `len` と同じ名前の変数を新しく宣言しています。`legal` が制約するのは隠れた `packet` 側の `len` です。表示する `p.len` は 0〜255 のどの値にもなります。

![len を再宣言 → 制約は基底の len → 派生の len → 0〜255。制約を追加 → len は 1 つ → 1〜16 と 8 超 → 9〜16。同名のプロパティは上書きではなく、別の変数として両方が残ります](figures/KL-RAND-006.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class packet;
    rand bit [7:0] len;
    constraint legal { len inside {[1:16]}; }
  endclass
  class big_packet extends packet;
    rand bit [7:0] len;
  endclass
  big_packet p = new;
  initial if (p.randomize()) $display("%0d", p.len);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-006 --lang ja demo.sv
```

**7 行 20 列** に `KL-RAND-006` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 範囲を狭める | 変数は宣言し直さず、制約だけを追加します。継承した制約も同時に効きます。 |
| 範囲や幅を変える | 基底クラスの制約を同じ名前で置き換えるか、幅をクラスのパラメータにします。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,7 +4,7 @@
     constraint legal { len inside {[1:16]}; }
   endclass
   class big_packet extends packet;
-    rand bit [7:0] len;
+    constraint big { len > 8'd8; }
   endclass
   big_packet p = new;
   initial if (p.randomize()) $display("%0d", p.len);
```

## 検出範囲と根拠

派生クラスの `rand` または `randc` 変数が、基底クラスの同名の乱数変数を隠し、その変数を基底クラスの有効な制約が参照している場合を調べます。派生クラスが制約を同じ名前で置き換えた場合、派生クラスの制約が `super.len` のように隠れた変数も参照する場合、基底クラスの変数が `local` の場合は除きます。派生クラスに別の制約があっても、基底クラスの制約が効かないことに変わりはないため指摘します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `base` | `"packet"` |
| `constraint` | `"legal"` |
| `variable` | `"len"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8.14、18.5.2 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_class.cpp) · [回帰試験](../../../tests/test_semantics_class.py)

---

[← KL-RAND-005](KL-RAND-005.md) · [索引](README.md) · [KL-RAND-007 →](KL-RAND-007.md)
