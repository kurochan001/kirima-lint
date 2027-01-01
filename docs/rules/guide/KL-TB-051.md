# KL-TB-051　Verilator が誤計算するテストベンチの形

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

Verilator 5.052 と 5.054 は、一部の記述をエラーなしで受理し、規格と異なる動作をしました。`$fatal` で終わる実行では `final` が動かず、失敗したときほど必要なまとめが残りません。

![final で表示 → errors = 1 → $fatal → まとめは出ない。先に表示 → errors = 1 → errors=1 を表示 → $fatal。Verilator 5.054 での実行結果です。規格上は、$fatal の後に final を実行します](figures/KL-TB-051.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int errors = 0;
  initial #10 begin
    errors++;
    $fatal(1, "mismatch");
  end
  final $display("errors=%0d", errors);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-051 --lang ja demo.sv
```

**7 行 3 列** に `KL-TB-051` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Verilator で実行する | まとめを `$fatal` の前に表示するか、誤りを `$display` で報告して数え、最後に `$finish` で終わります。`$error` も既定では実行をその場で止め、`final` を実行しません。 |
| 別のツールだけで使う | この規則を選びません。Verilator の版を更新したら、同じ例で結果を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   int errors = 0;
   initial #10 begin
     errors++;
+    $display("errors=%0d", errors);
     $fatal(1, "mismatch");
   end
-  final $display("errors=%0d", errors);
 endmodule
```

## 検出範囲と根拠

実測した次の形だけを調べます。版は自動判別しません。`finalAfterFatal` は、解析したソースに `$fatal` が 1 か所でもあれば、すべての `final` を指摘します。

| `form` | 対象の形 | 観測した結果 | 回避策 |
|---|---|---|---|
| `finalAfterFatal` | `$fatal` を呼ぶソースにある `final` | `$fatal` で終わると `final` を実行しない | `$fatal` の前に表示する |
| `covergroupStop` | カバーグループの `stop()` | その後もサンプリングを続ける | `sample()` の呼び出しを条件で止める |
| `largeDecimal` | 2147483647 を超えるサイズなしの 10 進数を、より広い整数または実数に変換する | 負の値として符号拡張する | `64'd` のようにサイズを書く |
| `partialSliceUnpack` | 左辺の `{<<N{…}}` で、全体の幅が N の倍数ではない | ビット順が規格と異なる | 倍数の幅にそろえる |

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"finalAfterFatal"` |
| `tool` | `"Verilator"` |
| `versions` | `"5.052, 5.054"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.7.1、9.2.3、11.4.14.3、19.8、20.10 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_tools.cpp) · [回帰試験](../../../tests/test_suite_tools.py)

---

[← KL-TB-050](KL-TB-050.md) · [索引](README.md) · [KL-TB-052 →](KL-TB-052.md)
