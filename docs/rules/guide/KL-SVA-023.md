# KL-SVA-023　止めたまま再開しないアサーション

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

引数のない `$assertoff` は、設計全体のアサーションを止めます。`$asserton` を呼ぶまで再開しないため、リセット中だけ止めるつもりでも、その後の違反はすべて見逃されます。

![$assertoff だけ → リセット中は停止 → 解除後も停止 → 違反を見逃す。途中で再開 → リセット中は停止 → 解除後に再開 → 違反を報告。止める期間の終わりに、$asserton を呼びます](figures/KL-SVA-023.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, valid, ready);
  check: assert property (@(posedge clk) valid |-> ready);
  initial begin
    $assertoff;
    wait (rst_n);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-023 --lang ja demo.sv
```

**4 行 5 列** に `KL-SVA-023` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| リセット中の違反を無視する | 解除の後で `$asserton` を呼ぶか、プロパティに `disable iff (!rst_n)` を付けます。 |
| 一部のアサーションだけを止める | `$assertoff(0, 対象の階層名)` のように対象を指定します。 |
| 実行ごとに選んで止める | `$test$plusargs` などの条件の中で呼びます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,5 +3,6 @@
   initial begin
     $assertoff;
     wait (rst_n);
+    $asserton;
   end
 endmodule
```

## 検出範囲と根拠

範囲を指定しない `$assertoff`、`$assertkill`、それらに当たる `$assertcontrol` が条件なしで呼ばれ、設計のどこにも再開の呼び出しがない場合を調べます。タスクや関数の中の呼び出しは、プロセスから条件なしで届く場合だけ対象です。クラスのメソッドは、呼び出しが見つからなくてもライブラリから呼ばれるものとして扱います。条件文の中の呼び出し、階層や種類を指定した呼び出し、間に待ちのない `$finish` が続く呼び出しは除きます。VPI や DPI-C からの再開は分かりません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `call` | `"$assertoff"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 20.11 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_sva.cpp) · [回帰試験](../../../tests/test_issues_sva.py)

---

[← KL-SVA-022](KL-SVA-022.md) · [索引](README.md) · [KL-COV-001 →](KL-COV-001.md)
