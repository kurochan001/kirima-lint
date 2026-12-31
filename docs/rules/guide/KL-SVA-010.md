# KL-SVA-010　非重複含意の直後の過去値

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#sva-formal)　／　`tb` · `--check` · **助言**

前件が時点 t で終わると、後件を判定するのは t+1 です。その時点で `$past(b)` が読むのは t の値です。

![過去値を読む → t で a が成立 → t+1 で判定 → 参照値は b(t)。現在値を読む → t で a が成立 → t+1 で判定 → 参照値は b(t+1)。判定を行う時点と値を取り出す時点を区別します。](figures/KL-SVA-010.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, a, b, c);
  assert property (@(posedge clk) a |=> $past(b));
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-SVA-010 --lang ja demo.sv
```

**2 行 41 列** に `KL-SVA-010` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 次のサンプルの値を検査する | 対照例のように `b` を直接調べます。 |
| 前件終端の値を次のサンプルで使う | 元の記述を保ちます。判定時点を前に移すと無効化や検証の打ち切り時の振る舞いが変わり得ます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic clk, rst_n, a, b, c);
-  assert property (@(posedge clk) a |=> $past(b));
+  assert property (@(posedge clk) a |=> b);
 endmodule
```

## 検出範囲と根拠

後件全体が単純な信号の `$past(b)` または `$past(b,1)` で、前件の長さが固定の形を扱います。比較式の一部、ゲートや別クロックの指定は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `checkOffset` | `1` |
| `clock` | `"posedge clk"` |
| `depth` | `1` |
| `disableIff` | `false` |
| `implication` | `"\|=>"` |
| `sampledOffset` | `0` |
| `sampledSignal` | `"b"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16.9、16.12 節 · [評価結果](../../EVALUATION.ja.md#sva-formal) · [実装](../../../src/sva_endpoints.cpp) · [回帰試験](../../../tests/test_sva_endpoints.py)

---

[← KL-SVA-009](KL-SVA-009.md) · [索引](README.md) · [KL-SVA-011 →](KL-SVA-011.md)
