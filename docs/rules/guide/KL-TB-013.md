# KL-TB-013　真偽値とのビット AND で上位ビットを無視

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-contracts)　／　`tb` · `--check` · **警告**

`flags` が `4'b0110` のとき、`!$onehot(flags)` は真です。それでも `flags & !$onehot(flags)` は 0 です。右辺の 1 ビットがゼロ拡張され、左辺の最下位しか判定に効きません。

![ビット AND → 0110 & 0001 → 0000 → 偽。論理 AND → 非ゼロ && 真 → 1 → 真。同じ入力でも、どのビットを条件に含めるかで結果が変わります。](figures/KL-TB-013.svg)

## 検出例

この検査は UVM を読み込んでいないテストベンチにも使えます。

`demo.sv`

```systemverilog
module demo(input bit [3:0] flags);
  initial begin
    if (flags & !$onehot(flags))
      $display("multiple flags");
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-013 --lang ja demo.sv
```

**3 行 15 列** に `KL-TB-013` が 1 件（`warning`、終了値 `1`）。 同じ演算の `slang/bitwise-op-mismatch` を統合したため、元の警告の重大度を保ちます。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 非ゼロと複数選択を調べる | `(flags != '0) && !$onehot(flags)` と書き、各条件の意図を分けます。 |
| 最下位ビットを調べる | 検査するビットの添字を明示します。昇順の宣言では右端の添字が最下位です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input bit [3:0] flags);
   initial begin
-    if (flags & !$onehot(flags))
+    if ((flags != '0) && !$onehot(flags))
       $display("multiple flags");
   end
 endmodule
```

## 検出範囲と根拠

if、while、do while、for の条件全体が、符号なしの多ビット信号名と 1 ビットの否定・比較・対象のシステム関数とのビット AND のときに検出します。左右の順は問いません。数値マスク、ビット選択、符号付きベクタ、明示キャストは除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `lsbIndex` | `0` |
| `predicate` | `"!"` |
| `predicateSide` | `"right"` |
| `signal` | `"flags"` |
| `width` | `4` |

IEEE 1800-2023 11.4.7、11.4.8、11.6.1 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-contracts) · [実装](../../../src/boolean_guard.cpp) · [回帰試験](../../../tests/test_boolean_guard.py)

---

[← KL-TB-012](KL-TB-012.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
