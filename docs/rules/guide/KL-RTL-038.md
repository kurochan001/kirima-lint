# KL-RTL-038　折り返すカウンターの上限超過

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#unr-coverage)　／　`rtl` · `--check` · **助言**

0 から 1 ずつ加算して 9 で 0 に戻すと、9 への到達には時間がかかっても 10 には進みません。上限ちょうどの分岐と、上限超過の分岐を区別します。

![元の分岐 → 7 → 8 → 8 → 9 → 9 で 0 へ戻る。加算幅を変更 → 6 → 8 → 8 → 10 → 10 で 1 へ戻る。上限の値と超過の条件が一致し、加算幅が 1 のときに調べます。](figures/KL-RTL-038.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, en);
  logic [3:0] count = 4'd0;
  always_ff @(posedge clk) begin
    if (en) begin
      if (count == 4'd9) count <= 4'd0;
      else if (count > 4'd9) count <= 4'd1;
      else count <= count + 4'd1;
    end
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-038 --lang ja demo.sv
```

**6 行 16 列** に `KL-RTL-038` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 異常値を検知したい | 上限超過の保護を保ち、異常値の注入方法と復帰仕様を確認します。 |
| 2 ずつ進む仕様にする | 対照例では 8 の次が 10 になるため、上限超過の分岐を通って 1 に戻ります。数え方を変更する例です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -4,7 +4,7 @@
     if (en) begin
       if (count == 4'd9) count <= 4'd0;
       else if (count > 4'd9) count <= 4'd1;
-      else count <= count + 4'd1;
+      else count <= count + 4'd2;
     end
   end
 endmodule
```

## 検出範囲と根拠

既知の初期値と他の定数代入がすべて上限以下で、同一の符号なし変数について `== K`、`> K`、単位加算がこの順に並ぶ形に限ります。外部ロード、別の加算幅、初期値なしは除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `counter` | `"count"` |
| `initial` | `0` |
| `limit` | `9` |
| `step` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、12.4 節 · [評価結果](../../EVALUATION.ja.md#unr-coverage) · [実装](../../../src/unr_states.cpp) · [回帰試験](../../../tests/test_unr_states.py)

---

[← KL-RTL-037](KL-RTL-037.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
