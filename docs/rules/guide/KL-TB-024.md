# KL-TB-024　定数遅延から分かるセットアップ時間不足

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

子の `$setup` は立ち上がり前の 3 ns にデータが安定していることを求めます。4 ns でデータを変え、5 ns で立ち上げると間隔は 1 ns です。

![間隔不足 → 4 ns データ変化 → 5 ns 立上り → 2 ns 不足。条件を満たす → 4 ns データ変化 → 7 ns 立上り → 間隔 3 ns。同じ時間単位で定数遅延を加算しています。等しい間隔は検出しません。](figures/KL-TB-024.svg)

## 検出例

`demo.sv`

```systemverilog
`timescale 1ns/1ps
module demo_sample(input wire clk, data);
  specify
    $setup(data, posedge clk, 3);
  endspecify
endmodule
module demo;
  logic clk, data;
  demo_sample dut(clk, data);
  initial begin
    clk = 0;
    data = 0;
    #4 data = 1;
    #1 clk = 1;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-024 --lang ja demo.sv
```

**14 行 8 列** に `KL-TB-024` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 正常な刺激を与える | 受信側の要求時間を満たすように刺激の時刻を変更します。制約値を緩める前に回路仕様を確認します。 |
| 違反を注入する | 予想する違反時刻と件数を記録し、実行時の報告と照合します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -11,6 +11,6 @@
     clk = 0;
     data = 0;
     #4 data = 1;
-    #1 clk = 1;
+    #3 clk = 1;
   end
 endmodule
```

## 検出範囲と根拠

親の 1 本の `initial` が直接接続した 1 ビット変数を定数の整数遅延で駆動する場合に、子の `specify` の単純な `$setup` と比較します。同一時刻、時間単位の異なる接続や動的な刺激は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `actual` | `1` |
| `clock` | `"clk"` |
| `clockTime` | `5` |
| `data` | `"data"` |
| `dataTime` | `4` |
| `edge` | `"posedge"` |
| `instance` | `"dut"` |
| `required` | `3` |
| `timeUnit` | `"1ns"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 31.3 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_setup.cpp) · [回帰試験](../../../tests/test_verify_edges.py)

---

[← KL-TB-023](KL-TB-023.md) · [索引](README.md) · [KL-TB-025 →](KL-TB-025.md)
