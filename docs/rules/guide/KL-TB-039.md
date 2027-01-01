# KL-TB-039　基底クラスの new が呼ぶメソッドと初期化の順序

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

`child` のプロパティが初期化されるのは、基底クラスの `new` が終わった後です。基底クラスの `new` から呼ばれた `setup` が `depth` を 16 にしても、宣言の初期値 4 で上書きされます。

![setup で設定 → setup : 16 → 初期値 4 を代入 → depth = 4。child の new → 初期値 4 を代入 → new : 16 → depth = 16。派生クラスのプロパティは、super.new から戻った後に初期化されます](figures/KL-TB-039.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class base;
    function new(); setup(); endfunction
    virtual function void setup(); endfunction
  endclass
  class child extends base;
    int depth = 4;
    virtual function void setup(); depth = 16; endfunction
  endclass
  child c = new;
  initial $display("%0d", c.depth);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-039 --lang ja demo.sv
```

**8 行 36 列** に `KL-TB-039` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 派生クラスで値を決める | 派生クラスの `new` で、`super.new()` の後に代入します。 |
| 設定用のメソッドを使う | `new` から呼ばず、オブジェクトの生成後に呼びます。UVM では `build_phase` などが該当します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,7 +5,7 @@
   endclass
   class child extends base;
     int depth = 4;
-    virtual function void setup(); depth = 16; endfunction
+    function new(); super.new(); depth = 16; endfunction
   endclass
   child c = new;
   initial $display("%0d", c.depth);
```

## 検出範囲と根拠

基底クラスの `new` が仮想メソッドを直接呼び、そのオーバーライドが派生クラス自身のプロパティに書き込む場合を調べます。宣言に初期値がないプロパティも、型の初期値に戻るため対象です。静的プロパティ、基底クラスのプロパティ、派生クラスの `new` で設定し直す場合、`super.` を付けた呼び出しは除きます。`initializer` は宣言に初期値があるかを示します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `base` | `"base"` |
| `initializer` | `true` |
| `method` | `"setup"` |
| `property` | `"depth"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8.7 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_class.cpp) · [回帰試験](../../../tests/test_semantics_class.py)

---

[← KL-TB-038](KL-TB-038.md) · [索引](README.md) · [KL-TB-040 →](KL-TB-040.md)
