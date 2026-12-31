# KL-COV-002　遷移ビンの中間にあるカンマ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

`(1 => 2, 3 => 4)` は中間値が 2 または 3 になる 3 サンプルの遷移です。独立した 2 本の遷移はそれぞれ括弧で囲みます。

![括弧が一組 → 開始値 1 → 2 または 3 → 到達値 4。括弧が二組 → 1 → 2 → または → 3 → 4。この例ではどちらも 2 ビンです。必要なサンプル数が異なります。](figures/KL-COV-002.svg)

## 検出例

`demo.sv`

```systemverilog
module m;
  bit [2:0] state;
  covergroup flow;
    cp: coverpoint state {
      bins hops[] = (1 => 2, 3 => 4);
      bins pairs = (0, 1 => 4, 5);
    }
  endgroup
  flow cg = new;
  initial begin
    state = 2;
    cg.sample();
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-002 --lang ja demo.sv
```

**5 行 28 列** に `KL-COV-002` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 途中で分岐する経路 | 括弧を保ち、1→2→4 と 1→3→4 の両方をサンプルします。 |
| 独立した遷移 | 括弧を分け、1→2 と 3→4 を別々に測定します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   bit [2:0] state;
   covergroup flow;
     cp: coverpoint state {
-      bins hops[] = (1 => 2, 3 => 4);
+      bins hops[] = (1 => 2), (3 => 4);
       bins pairs = (0, 1 => 4, 5);
     }
   endgroup
```

## 検出範囲と根拠

通常の遷移ビンで 2 個の矢印に挟まれた値のリストを調べます。整数リテラルと名前を扱い、端のリストだけ、反復、範囲、ワイルドカードは除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bin` | `"hops"` |
| `sampleCount` | `3` |
| `steps` | `[["1"], ["2", "3"], ["4"]]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.5.2 節 · [実装](../../../src/cov_pitfalls.cpp) · [回帰試験](../../../tests/test_cov_pitfalls.py)

---

[← KL-COV-001](KL-COV-001.md) · [索引](README.md) · [KL-COV-003 →](KL-COV-003.md)
