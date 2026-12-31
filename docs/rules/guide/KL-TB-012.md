# KL-TB-012　配列の合計が集約中に桁落ち

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **警告**

`sum()` の集約幅は、要素または `with` 内の式の型で決まります。8 ビットの 200 と 100 を足すと 44 になり、32 ビットの変数へ代入しても 300 には戻りません。

![要素のまま → 200 + 100 → 8 bit で集約 → 32 bit の 44。with で拡張 → 200 + 100 → 32 bit で集約 → 32 bit の 300。この配列の最大合計は 510 なので、符号なしで 9 ビットあれば保持できます。](figures/KL-TB-012.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  bit [7:0] data[2] = '{200, 100};
  bit [31:0] total;
  initial begin
    total = data.sum();
    $display("total %0d", total);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-012 --lang ja demo.sv
```

**5 行 13 列** に `KL-TB-012` が 1 件（`warning`、終了値 `1`）。 同じ演算の `slang/width-expand` を統合したため、元の警告の重大度を保ちます。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 合計を保持する | 各項を加算前に必要な幅にします。大きな配列では int でも足りないことがあります。 |
| 桁あふれを利用する | 剰余の幅を明記します。X/Z を扱うときは 2 値の int への変換にも注意します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   bit [7:0] data[2] = '{200, 100};
   bit [31:0] total;
   initial begin
-    total = data.sum();
+    total = data.sum() with (32'(item));
     $display("total %0d", total);
   end
 endmodule
```

## 検出範囲と根拠

符号なし整数の固定長配列で、より広い変数への代入・初期化または制約の比較を調べます。1 要素、動的配列、十分な拡幅は除きます。必要幅は要素数と型の範囲から求めます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `constraint` | `false` |
| `count` | `2` |
| `fromWidth` | `8` |
| `requiredWidth` | `9` |
| `termWidth` | `8` |
| `toWidth` | `32` |
| `withClause` | `false` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.12.3、18.5.7.2 節 · [実装](../../../src/array_pitfalls.cpp) · [回帰試験](../../../tests/test_array_pitfalls.py)

---

[← KL-TB-011](KL-TB-011.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
