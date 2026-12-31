# KL-SVA-015　子の前提による親の違反の見落とし

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

子モジュールが「取り出すときにはデータがある」と仮定しています。親が入力をそのまま取り出し要求に接続すると、空のときの要求は仮定を満たせず、フォーマル検証の探索から外れます。

![要求を直結 → 空のときに要求 → 子の前提に違反 → 探索から除外。親で条件を確認 → 空のときに要求 → take は 0 → 子は読み出さない。子の前提を満たす責任がどこにあるかを明示します](figures/KL-SVA-015.svg)

## 検出例

`demo.sv`

```systemverilog
module demo_slot(input wire clk, put, take, output logic full);
  always_ff @(posedge clk) begin
    if (take) full <= 0;
    else if (put) full <= 1;
  end
  a: assume property (@(posedge clk) take |-> full);
endmodule
module demo(input wire clk, put, request);
  wire full;
  wire take = request;
  demo_slot u (.*);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-015 --lang ja demo.sv
```

**6 行 38 列** に `KL-SVA-015` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 親で要求を制御する | データがある場合だけ子へ渡します。要求を保留するか捨てるかは別途規定します。 |
| 入力側の契約に頼る | 子の仮定を上位で検証対象に切り替え、許される全入力で守られるか確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -7,6 +7,6 @@
 endmodule
 module demo(input wire clk, put, request);
   wire full;
-  wire take = request;
+  wire take = request && full;
   demo_slot u (.*);
 endmodule
```

## 検出範囲と根拠

子の入力から出力への同じサンプルの含意を、親の入力ポートから直接または 1 本の配線を経由する接続と照合します。上位の環境が入力を制約しているかは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `childInput` | `"take"` |
| `childOutput` | `"full"` |
| `instance` | `"u"` |
| `parentInput` | `"request"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.14 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_contract.cpp) · [回帰試験](../../../tests/test_series_contract.py)

---

[← KL-SVA-014](KL-SVA-014.md) · [索引](README.md) · [KL-SVA-016 →](KL-SVA-016.md)
