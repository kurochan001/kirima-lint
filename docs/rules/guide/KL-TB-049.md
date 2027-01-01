# KL-TB-049　同期駆動の直後に読む信号

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

クロッキングブロックへの `<=` は、信号をその場では変えません。更新は出力スキューの時刻の Re-NBA 領域で行われます。代入の直後や、ちょうどスキューだけ待った時点では、まだ古い値を読みます。

![2 ns 後に読む → cb.valid <= 1 → 7 ns で読む → 0（更新前）。3 ns 後に読む → cb.valid <= 1 → 7 ns で更新 → 8 ns で 1。クロックのエッジは 5 ns、出力スキューは 2 ns です](figures/KL-TB-049.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ns; timeprecision 1ns;
  bit clk;
  logic valid = 0;
  clocking cb @(posedge clk);
    default output #2;
    output valid;
  endclocking
  initial begin
    @(cb);
    cb.valid <= 1;
    #2 $display("%b", valid);
  end
  initial #5 clk = 1;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-049 --lang ja demo.sv
```

**12 行 23 列** に `KL-TB-049` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 駆動した値を確かめる | スキューより後まで待つか、次の `@(cb)` で入力のクロッキング変数から読みます。 |
| 同じ時刻の最後の値を表示する | `$strobe` を使います。 |
| 更新前の値を調べる | 意図を注記し、[期限付きの除外](../../POLICY.ja.md)に登録します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,7 +9,7 @@
   initial begin
     @(cb);
     cb.valid <= 1;
-    #2 $display("%b", valid);
+    #3 $display("%b", valid);
   end
   initial #5 clk = 1;
 endmodule
```

## 検出範囲と根拠

クロッキング変数への `<=` の後、同じ処理が元の信号を読む箇所を調べます。時間を進めない読み出しと、定数の遅延の合計がスキューと等しい読み出しが対象です。途中の時刻では更新前の値だと明らかなので指摘しません。`$strobe` と `$monitor`、別の待機を挟む読み出し、ループをまたぐ順序も除きます。スキューを計算できない場合、`skew` は `null` です。

元の事例は kirimasim-tests の [#42](https://github.com/kurochan001/kirimasim-tests/issues/42) です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clockvar` | `"valid"` |
| `elapsed` | `2.0` |
| `signal` | `"valid"` |
| `skew` | `2.0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 14.4、14.16 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_run.cpp) · [回帰試験](../../../tests/test_suite_run.py)

---

[← KL-TB-048](KL-TB-048.md) · [索引](README.md) · [KL-TB-050 →](KL-TB-050.md)
