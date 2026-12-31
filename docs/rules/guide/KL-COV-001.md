# KL-COV-001　cross の全軸が乱数に依存

[規則一覧](README.md) · [用語](README.md#glossary) · [機能カバレッジ](README.md#cov)　／　`tb` · `--check` · **助言**

`x` と `y` がそれぞれ 0〜3 なら、値の組は 16 通りです。8 回のサンプルで観測できる異なる組は多くても 8 通りで、重複すればさらに減ります。値の組と実際の cross bin は別なので、この計算だけでカバレッジ率は決まりません。

![値の組は 4 × 4 = 16 通り。8 回の観測では、重複がなくても 8 通りまで。](figures/KL-COV-001.svg)

## 検出例

`demo.sv`

```systemverilog
module samples;
  int unsigned x, y;
  covergroup pairs;
    a: coverpoint x;
    b: coverpoint y;
    xy: cross a, b;
  endgroup

  pairs cg;
  initial begin
    cg = new;
    repeat (8) begin
      x = $urandom_range(3);
      y = $urandom_range(3);
      cg.sample();
    end
  end
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-COV-001 demo.sv
```

**6 行 5 列** に `KL-COV-001` が 1 件（`advice`、終了値 `0`）。関連位置はcross の軸（4 行 5 列）、乱数による駆動（13 行 11 列）、cross の軸（5 行 5 列）、乱数による駆動（14 行 11 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべての値の組が必須 | 対照例は二重ループで 16 通りを個別にサンプルします。必要な値域と bin の切り方を対応付け、不正な組が含まれないか確認します。 |
| 乱数で広く探索したい | 乱数試験を残し、未観測の重要な組を狙う試験を追加します。乱数列を変えないように再現用のシードや生成順も記録します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -11,6 +11,4 @@
     cg = new;
-    repeat (8) begin
-      x = $urandom_range(3);
-      y = $urandom_range(3);
-      cg.sample();
+    for (x = 0; x < 4; x++) begin
+      for (y = 0; y < 4; y++) cg.sample();
     end
```

**確認方法**　軸ごとに全値が出ても組がそろうとは限りません。実際に必要なペアを表にし、観測済み、未観測、仕様上不可能の区別を付けます。

## 検出範囲と根拠

- **検出条件**　イベント・引数なしのモジュール内 covergroup で、全軸が別の単純な変数を参照する明示的な coverpoint。各変数は初期値がなく、`initial` の単一の代入から `$urandom` または範囲を持つ `$urandom_range` で駆動されます。
- **対象外・限界**　明示 bin、`iff`、追加の参照や駆動、関数経由、上下限が同じ場合。試行回数や未達の組、到達不能性は判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| カバーポイント | `axes[0].coverpoint` | `a` |
| 乱数関数 | `axes[0].generator` | `$urandom_range` |
| 対象の変数 | `axes[0].variable` | `x` |
| カバーポイント | `axes[1].coverpoint` | `b` |
| 乱数関数 | `axes[1].generator` | `$urandom_range` |
| 対象の変数 | `axes[1].variable` | `y` |
| 対象グループ | `covergroup` | `pairs` |
| 対象のクロス | `cross` | `xy` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19、18 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#coverage) · [実装](../../../src/coverage.cpp) · [回帰試験](../../../tests/test_coverage.py)

## 関連規則

[KL-RAND-001　即時アサーションの中で刺激を生成](KL-RAND-001.md) · [KL-RAND-002　インライン制約で隠れた同名の変数](KL-RAND-002.md)

---

[← KL-SVA-016](KL-SVA-016.md) · [索引](README.md) · [KL-COV-002 →](KL-COV-002.md)
