# KL-RTL-057　PLIC のしきい値と同じ優先度での通知

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`rtl` · `--check` · **助言**

PLIC は、保留中で許可された割り込みのうち、優先度がしきい値を超えるものを通知します。しきい値 2 で優先度 2 の割り込みを通すと、ソフトウェアがマスクしたつもりの割り込みまで届きます。

![>= で比較 の場合は 0 → 1　誤通知 → 1。> で比較 の場合は 0 → 0　抑止 → 1。しきい値 2、要求は保留中、通知許可ありとします。タイマの境界とは異なります。](figures/KL-RTL-057.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic pending, enabled,
            input logic [2:0] source_priority, threshold_value,
            output wire supervisor_irq);
  assign supervisor_irq = pending && enabled && (source_priority >= threshold_value);
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-057 --lang ja demo.sv
```

**4 行 66 列** に `KL-RTL-057` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| PLIC の通知を作る | 優先度としきい値を `>` で比較します。しきい値を優先度と同じ値から 1 段下げる試験も用意します。 |
| 独自の割り込み制御で一致時にも通知する | 対象の仕様で一致を含める理由を明示し、PLIC 用の規則を適用する範囲を絞ります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo(input logic pending, enabled,
             input logic [2:0] source_priority, threshold_value,
             output wire supervisor_irq);
-  assign supervisor_irq = pending && enabled && (source_priority >= threshold_value);
+  assign supervisor_irq = pending && enabled && (source_priority > threshold_value);
 endmodule
```

## 検出範囲と根拠

`supervisor_irq`、`machine_irq` などへの連続代入・ネット宣言で、同じ幅の符号なし優先度としきい値の比較を検査します。逆順は `threshold_value < source_priority` が対照です。許可ビットの選択や割り込み番号の仲裁は判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `expectedOperator` | `">"` |
| `left` | `"source_priority"` |
| `operator` | `">="` |
| `right` | `"threshold_value"` |
| `target` | `"supervisor_irq"` |
| `width` | `3` |

[RISC-V PLIC · Priority Thresholds](https://docs.riscv.org/reference/plic/plic-thresholds.html) · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_timer.cpp) · [回帰試験](../../../tests/test_soc_timer.py)

---

[← KL-RTL-056](KL-RTL-056.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
