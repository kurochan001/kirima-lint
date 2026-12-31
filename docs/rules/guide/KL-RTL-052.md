# KL-RTL-052　連続して受理した要求の取りこぼし

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`rtl` · `--check` · **助言**

要求ごとに 1 回の応答が必要なポートを考えます。`gnt` が常に 1 なのに、`pending` が 1 の分岐では要求を調べず応答を下げると、連続した 2 件目を取りこぼします。

![常時許可 → 要求 A を受理 → 要求 B も受理 → B の応答なし。処理中は待機 → 要求 A を受理 → 要求 B は保留 → 再度の許可で受理。要求の数だけでなく受理した数と応答数を比べます](figures/KL-RTL-052.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input wire clk, req, output wire gnt, output logic rvalid);
  logic pending;
  assign gnt = 1'b1;
  always_ff @(posedge clk) begin
    if (pending) begin
      pending <= 1'b0;
      rvalid <= 1'b0;
    end else if (req) begin
      pending <= 1'b1;
      rvalid <= 1'b1;
    end else rvalid <= 1'b0;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-052 --lang ja demo.sv
```

**3 行 16 列** に `KL-RTL-052` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 毎クロック処理する | 連続した要求にもそれぞれ応答を生成します。データも同じ順序で返します。 |
| 処理中は新規要求を受けない | `gnt` を下げます。送信側が受理まで要求を維持できることが条件です。実際の回路では処理中フラグの初期化も必要です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input wire clk, req, output wire gnt, output logic rvalid);
   logic pending;
-  assign gnt = 1'b1;
+  assign gnt = !pending;
   always_ff @(posedge clk) begin
     if (pending) begin
       pending <= 1'b0;
```

## 検出範囲と根拠

同じ接頭辞の要求、許可、応答有効ポートと、処理中フラグと応答を交互に下げ上げする分岐を照合します。常時許可か要求の直結が対象です。プロトコル自体は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `pending` | `"pending"` |
| `request` | `"req"` |
| `responseValid` | `"rvalid"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2、10.4.2 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_rtl.cpp) · [回帰試験](../../../tests/test_series_rtl.py)

---

[← KL-RTL-051](KL-RTL-051.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
