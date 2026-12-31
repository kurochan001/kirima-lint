# KL-RTL-042　一括クリアで 1 個だけ異なるカウンタ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

例ではリセット時に全カウンタがゼロに戻ります。一方、`rst_n` が 1 のときに `clear` を立てると、`c` だけが直前の値を保持します。

![リセット → rst_n = 0 → a と b は 0 → c も 0。クリアのみ → rst_n = 1、clear = 1 → a と b は 0 → c は前の値。クリア前に c を非ゼロにして、保持とゼロ化を見分けます。](figures/KL-RTL-042.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, clear, output logic [7:0] a, b, c);
  always_ff @(posedge clk) begin
    if (!rst_n || clear) begin
      a <= '0;
      b <= '0;
      c <= rst_n ? c : 8'd0;
    end else begin
      a <= a + 8'd1;
      b <= b + 8'd1;
      c <= c + 8'd1;
    end
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-042 --lang ja demo.sv
```

**6 行 12 列** に `KL-RTL-042` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 全統計を消す | 対照例のようにゼロを代入します。各カウンタを非ゼロにした後、クリアと加算の同時発生も試します。 |
| 通算値を残す | 保持条件を仕様に明記し、リセット時とクリア時を分けて期待値を設定します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,7 +3,7 @@
     if (!rst_n || clear) begin
       a <= '0;
       b <= '0;
-      c <= rst_n ? c : 8'd0;
+      c <= '0;
     end else begin
       a <= a + 8'd1;
       b <= b + 8'd1;
```

## 検出範囲と根拠

単一エッジの `always_ff` で 2 信号の論理和を条件にした分岐が対象です。同じ幅で通常時に自己加算する 3 個以上のレジスタに対し、1 個だけ信号を読む式で残りが定数ゼロのときに報告します。加算は直接の代入でも、`else` のない `if` による条件付きの代入でも対象です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `counter` | `"c"` |
| `width` | `8` |
| `zeroedPeers` | `2` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_reset.cpp) · [回帰試験](../../../tests/test_ddr_reset.py)

---

[← KL-RTL-041](KL-RTL-041.md) · [索引](README.md) · [KL-RTL-043 →](KL-RTL-043.md)
