# KL-TB-034　静的な関数の再帰で共有される引数

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

モジュールの中で宣言した関数は、`automatic` を付けなければ静的です。再帰した呼び出しも同じ `n` を使うため、最も内側の呼び出しが書いた 0 が外側にも見えます。`total(3)` は 6 にならず 0 になります。

![static → total(3) → 全段で n = 0 → 結果は 0。automatic → total(3) → n = 1, 2, 3 → 結果は 6。静的な関数では、引数とローカル変数がすべての呼び出しで 1 組だけです](figures/KL-TB-034.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  function int total(input int n);
    int rest;
    if (n == 0) return 0;
    rest = total(n - 1);
    return rest + n;
  endfunction
  initial $display("%0d", total(3));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-034 --lang ja demo.sv
```

**5 行 12 列** に `KL-TB-034` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 再帰で計算する | `function automatic` とします。引数と変数が呼び出しごとに確保されます。 |
| 呼び出しの間で値を共有する | 共有する変数だけをサブルーチンの外に置きます。引数とローカル変数は `automatic` にすると区別できます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo;
-  function int total(input int n);
+  function automatic int total(input int n);
     int rest;
     if (n == 0) return 0;
     rest = total(n - 1);
```

## 検出範囲と根拠

静的なタスクと関数が自身を直接呼び、戻った後に引数やローカル変数を読む箇所を調べます。同じ式やループの中での読み出しも含みます。戻った後に使わない末尾の再帰、戻り値や代入で書き直してから読む変数、クラスのメソッドは除きます。別のサブルーチンを経由する再帰は判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `lifetime` | `"static"` |
| `shared` | `"n"` |
| `subroutine` | `"total"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 13.3.1、13.4.2 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_static.cpp) · [回帰試験](../../../tests/test_semantics_static.py)

---

[← KL-TB-033](KL-TB-033.md) · [索引](README.md) · [KL-TB-035 →](KL-TB-035.md)
