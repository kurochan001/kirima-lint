# KL-RAND-004　制約式の加算で桁上がりを失う

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

4 ビット同士の `a + b == 4'd2` は a と b がともに 9 でも成立します。比較する値を 5 ビットにすると、加算結果 18 と 2 が区別されます。

![4 bit 比較 → 9 + 9 → 和は 2 → 2 と一致。5 bit 比較 → 9 + 9 → 和は 18 → 2 と不一致。式の幅が解を変える例です。全制約の充足性は判定しません。](figures/KL-RAND-004.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  class packet;
    rand bit [3:0] a, b;
    constraint totals { a + b == 4'd2; }
  endclass
  packet p = new;
  initial if (!p.randomize()) $error;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-RAND-004 --lang ja demo.sv
```

**4 行 27 列** に `KL-RAND-004` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 数学上の和を制限する | 比較幅を広げるか、加算前に項を拡張します。解の集合が変わります。 |
| 下位ビットを制限する | 剰余を明示し、桁あふれを含む解と含まない解の両方を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module m;
   class packet;
     rand bit [3:0] a, b;
-    constraint totals { a + b == 4'd2; }
+    constraint totals { a + b == 5'd2; }
   endclass
   packet p = new;
   initial if (!p.randomize()) $error;
```

## 検出範囲と根拠

クラス制約やインライン制約の等価・不等価・大小比較で、片側に符号なしの単純な加算がある場合を調べます。明示的な剰余、キャスト、幅の足りる式は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `leftWidth` | `4` |
| `operator` | `"=="` |
| `requiredWidth` | `5` |
| `rightWidth` | `4` |
| `side` | `"left"` |
| `sumWidth` | `4` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.6、18.3 節 · [実装](../../../src/expression_pitfalls.cpp) · [回帰試験](../../../tests/test_expression_pitfalls.py)

---

[← KL-RAND-003](KL-RAND-003.md) · [索引](README.md) · [KL-RAND-005 →](KL-RAND-005.md)
