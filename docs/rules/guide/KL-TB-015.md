# KL-TB-015　換算後の実数時刻を等値比較

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`tb` · `--check` · **助言**

倍精度では大きな時刻を ns に換算すると隣り合う ps を表し分けられない場合があります。保存時刻と現在時刻が一致したかを `==` や `!=` で判定すると、違いを見逃す可能性があります。

![実数で比較 → 1 ps 差の大きな時刻 → 両方を ns に換算 → 同じ値になり得る。整数で比較 → 同じ 2 時刻 → ps のまま比較 → 差は 1。基準時刻が大きくなると、実数で区別できる時刻の間隔が広がります。](figures/KL-TB-015.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ps;
  timeprecision 1ps;
  realtime lost;
  initial if (lost / 1000.0 != $realtime / 1000.0) $display("different");
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-015 --lang ja demo.sv
```

**5 行 29 列** に `KL-TB-015` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同一の時刻刻みを判定する | 対照例のように保存と比較を同じ単位の整数で統一します。ここでは単位と精度が 1 ps です。 |
| 測定の誤差を許容する | 許容幅を仕様で決め、境界の前後で試験します。許容幅によっては実際のタイミング違反を見逃します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo;
   timeunit 1ps;
   timeprecision 1ps;
-  realtime lost;
-  initial if (lost / 1000.0 != $realtime / 1000.0) $display("different");
+  time lost;
+  initial if (lost != $time) $display("different");
 endmodule
```

## 検出範囲と根拠

`$realtime` を 1 以外の正の実数定数で割った値と、変数を含む値の浮動小数点での等値・不等値比較を調べます。時刻ゼロとの比較や大小の判定は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `divisor` | `1000.0` |
| `operator` | `"!="` |
| `timeOperand` | `"right"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_time.cpp) · [回帰試験](../../../tests/test_ddr_time.py)

---

[← KL-TB-014](KL-TB-014.md) · [索引](README.md) · [KL-TB-016 →](KL-TB-016.md)
