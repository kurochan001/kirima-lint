# KL-SVA-009　前件に複数の一致終端

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

同じ `a` を起点に 1 拍後と 2 拍後の両方で `b` が成立すると、両方の時点で `c` が必要です。最初の一致だけを選ぶと、2 回目の違反を見逃す可能性があります。

![すべての一致 → t で a が成立 → t+1 で b と c → t+2 でも b と c。最初の一致 → t で a が成立 → t+1 で b と c → この試行は終了。同じ開始点から b が 2 回一致する場合の違いです。](figures/KL-SVA-009.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assert property (@(posedge clk) a ##[1:2] b |-> c);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-009 --lang ja demo.sv
```

**2 行 37 列** に `KL-SVA-009` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべての一致を検査する | 元の記述を保ち、両方に一致する波形でも確認します。 |
| 最初の応答だけを検査する | 前件を `first_match` で囲みます。対照例は仕様をこの場合に限定します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assert property (@(posedge clk) a ##[1:2] b |-> c);
+  assert property (@(posedge clk) first_match(a ##[1:2] b) |-> c);
 endmodule
```

## 検出範囲と根拠

二つの項を結ぶ範囲遅延と、空一致を含まない単一項の連続反復を前件で調べます。省略形の `##[+]`、`##[*]`、`a[+]` も、`##[1:$]`、`##[0:$]`、`a[*1:$]` と同じように扱います。固定長、後件だけの範囲、`first_match` は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"posedge clk"` |
| `disableIff` | `false` |
| `implication` | `"\|->"` |
| `kind` | `"delay"` |
| `max` | `2` |
| `min` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9、16.12 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_timing.cpp) · [回帰試験](../../../tests/test_sva_timing.py)

---

[← KL-SVA-008](KL-SVA-008.md) · [索引](README.md) · [KL-SVA-010 →](KL-SVA-010.md)
