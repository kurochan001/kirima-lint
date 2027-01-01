# KL-COV-011　サンプルされない covergroup

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#runtime)　／　`tb` · `--check` · **助言**

`modes` は生成されていますが、サンプリングイベントも `sample()` の呼び出しもありません。値は一度も記録されず、シミュレーションを続けてもカバレッジは 0% のままです。

![きっかけなし → cg を生成 → mode が変化 → 0%。イベントあり → cg を生成 → posedge clk → 値を記録。生成しただけでは測定は始まりません](figures/KL-COV-011.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, input logic [1:0] mode);
  covergroup modes;
    coverpoint mode;
  endgroup
  modes cg = new();
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-011 --lang ja demo.sv
```

**2 行 14 列** に `KL-COV-011` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| クロックごとに測定する | サンプリングイベントを指定します。無効なサイクルも記録されるため、必要なら `iff` で絞ります。 |
| 取引の完了時に測定する | 完了を検出した箇所で `sample()` を呼びます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo(input logic clk, input logic [1:0] mode);
-  covergroup modes;
+  covergroup modes @(posedge clk);
     coverpoint mode;
   endgroup
   modes cg = new();
```

## 検出範囲と根拠

生成された covergroup について、解析した全ソースから `sample()` の呼び出しを探します。呼び出し元のファイルを含めないと誤って指摘するため、検証環境全体を渡して使ってください。呼び出しが実際に実行されるかは判定しません。生成されていない covergroup は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `covergroup` | `"modes"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.3、19.8 節 · [検証例](../../EVALUATION.ja.md#runtime) · [実装](../../../src/runtime_sampling.cpp) · [回帰試験](../../../tests/test_runtime_sampling.py)

---

[← KL-COV-010](KL-COV-010.md) · [索引](README.md) · [KL-AMS-001 →](KL-AMS-001.md)
