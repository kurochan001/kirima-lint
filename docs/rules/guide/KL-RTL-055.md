# KL-RTL-055　マシンタイマの期限と一致するサイクル

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`rtl` · `--check` · **助言**

比較値が 42 のとき、`mtime > mtimecmp` では 42 のサイクルに割り込みが立ちません。`==` なら 42 の瞬間だけ立ち、マスク中に 43 へ進むと要求が消えます。

![> で比較 の場合は 0 → 0　遅い → 1。>= で比較 の場合は 0 → 1　期限 → 1　維持。比較値 42 の例です。カウンタが期限に達した時点から保留が必要です。](figures/KL-RTL-055.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [63:0] mtime, mtimecmp, output wire timer_irq);
  assign timer_irq = mtime > mtimecmp;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-055 --lang ja demo.sv
```

**2 行 28 列** に `KL-RTL-055` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| マシンタイマ割り込みを作る | 符号なし 64 ビットで `mtime >= mtimecmp` とし、下位ワードの桁上がりをまたぐ期限でも前後 3 点を検査します。 |
| 期限一致の 1 サイクルパルスが必要 | イベントを別信号として扱います。マスク解除後も割り込みを受ける場合は保留状態を別途管理します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [63:0] mtime, mtimecmp, output wire timer_irq);
-  assign timer_irq = mtime > mtimecmp;
+  assign timer_irq = mtime >= mtimecmp;
 endmodule
```

## 検出範囲と根拠

`timer_irq` または `mtip` への連続代入・ネット宣言で、符号なし 64 ビットの `mtime` と `mtimecmp` を比較する形に限定します。逆順では `mtimecmp <= mtime` が対照です。単純な許可信号との論理積も扱います。カウンタの更新方法や割り込みが実際に受理された時刻は検証しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `expectedOperator` | `">="` |
| `left` | `"mtime"` |
| `operator` | `">"` |
| `right` | `"mtimecmp"` |
| `target` | `"timer_irq"` |
| `width` | `64` |

[RISC-V Privileged ISA · Machine Timer Registers](https://docs.riscv.org/reference/isa/priv/machine.html) · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_timer.cpp) · [回帰試験](../../../tests/test_soc_timer.py)

---

[← KL-RTL-054](KL-RTL-054.md) · [索引](README.md) · [KL-RTL-056 →](KL-RTL-056.md)
