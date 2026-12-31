# KL-RTL-050　書き込みクリアが隣のフラグにも反応

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

各ビットに 1 を書いて対応するフラグを消す W1C レジスタを考えます。`b` のクリア条件だけが複数ビットのリダクション OR になっています。新たなセットがなければ、ビット 0 だけに 1 を書いた場合も `b` が消えます。

![範囲で判定 → data = 0001 → いずれかが 1 → a と b が消える。個別に判定 → data = 0001 → ビット 1 は 0 → a だけが消える。書き込み許可があり、全フラグが 1 で新規イベントのない場合です。](figures/KL-RTL-050.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, wr, sel, x, y, z, input logic [7:0] data,
            output logic a, b, c);
  always_ff @(posedge clk) begin
    if (x) a <= 1'b1;
    else if (wr && sel && data[0]) a <= 1'b0;
    if (y) b <= 1'b1;
    else if (wr && sel && |data[3:0]) b <= 1'b0;
    if (z) c <= 1'b1;
    else if (wr && sel && data[2]) c <= 1'b0;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-050 --lang ja demo.sv
```

**7 行 27 列** に `KL-RTL-050` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 個別の割り込みを消す | 対照例のように該当ビットだけを選びます。フラグを同時に立ててから 1 ビットずつ消します。 |
| まとめて消すフラグがある | 個別フラグと集約フラグの関係を確認し、どの書き込みでまとめて消えるかを明示します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,7 +4,7 @@
     if (x) a <= 1'b1;
     else if (wr && sel && data[0]) a <= 1'b0;
     if (y) b <= 1'b1;
-    else if (wr && sel && |data[3:0]) b <= 1'b0;
+    else if (wr && sel && data[1]) b <= 1'b0;
     if (z) c <= 1'b1;
     else if (wr && sel && data[2]) c <= 1'b0;
   end
```

## 検出範囲と根拠

単一エッジの `always_ff` でセット優先のフラグ群を調べます。書き込み許可とデータ信号が同じで、リダクション OR の範囲に別々のフラグを個別クリアする 2 ビット以上が入る場合に限ります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `dataSignal` | `"data"` |
| `flag` | `"b"` |
| `left` | `3` |
| `overlappingFlags` | `2` |
| `right` | `0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 12.4 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/ddr_reset.cpp) · [回帰試験](../../../tests/test_template_clear.py)

---

[← KL-RTL-049](KL-RTL-049.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
