# KL-TB-023　クロックエッジと重なるリセット解除

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

テストベンチが立ち上がりを待って `rst_n = 1` を実行します。別の処理も同じ立ち上がりで `rst_n` を読むため、最初の動作サイクルが処理順で変わり得ます。

![同時に解除 → 立ち上がり → 解除と判定 → 旧値か新値。事前に解除 → 立ち下がり → rst_n = 1 → 次の立ち上がり。受信側が立ち上がりで判定する場合の例です。](figures/KL-TB-023.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, output logic active);
  logic rst_n = 0;
  initial begin
    repeat (4) @(posedge clk);
    rst_n = 1;
  end
  always @(posedge clk) begin
    if (!rst_n) active <= 0;
    else active <= 1;
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-023 --lang ja demo.sv
```

**5 行 5 列** に `KL-TB-023` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 次のエッジから動かす | 反対エッジで解除し、次の受信エッジまで値を保持します。 |
| 同じエッジの後で解除する | ノンブロッキング代入を使う場合は、そのエッジではリセット状態を観測することを確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo(input logic clk, output logic active);
   logic rst_n = 0;
   initial begin
-    repeat (4) @(posedge clk);
+    repeat (4) @(negedge clk);
     rst_n = 1;
   end
   always @(posedge clk) begin
```

## 検出範囲と根拠

`initial` 内でエッジ待ち直後にブロッキング代入でリセットを解除し、同じエッジでリセット条件を判定する組を調べます。名前と極性を照合します。実回路のリカバリ／リムーバル検査は行いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `activeLow` | `true` |
| `edge` | `"posedge clk"` |
| `reset` | `"rst_n"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.7、9.4、10.4 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_edges.cpp) · [回帰試験](../../../tests/test_verify_edges.py)

---

[← KL-TB-022](KL-TB-022.md) · [索引](README.md) · [KL-TB-024 →](KL-TB-024.md)
