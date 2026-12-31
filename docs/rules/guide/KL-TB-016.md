# KL-TB-016　目標時刻と現在時刻の実数差による遅延

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`tb` · `--check` · **助言**

大きな絶対時刻どうしの引き算では、目標時刻を求めた段階で失った小さな端数が差分に影響します。精度の半刻みに近い遅延では、丸め後のイベント時刻が変わる可能性があります。

![絶対時刻から → 大きな実数の目標値 → 現在時刻を引く → 端数の影響が残る。固定の間隔 → 開始時刻から → 5 ps 待つ → 開始の 5 ps 後。絶対時刻を守る設計か、直前の動作からの間隔を守る設計かを区別します。](figures/KL-TB-016.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ps;
  timeprecision 1ps;
  realtime target = 5.0;
  initial #(target - $realtime) $display("hit");
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-016 --lang ja demo.sv
```

**5 行 20 列** に `KL-TB-016` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 常に一定の時間だけ待つ | 対照例は時刻 0 から 5 ps 待つ場合です。実行開始が遅れると、絶対時刻 5 ps に合わせる動作とは異なります。 |
| 絶対時刻に合わせる | 目標と現在の時刻を同じ精度の整数で管理し、目標がすでに過ぎた場合の処理を決めてから差を求めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,5 +2,5 @@
   timeunit 1ps;
   timeprecision 1ps;
   realtime target = 5.0;
-  initial #(target - $realtime) $display("hit");
+  initial #5ps $display("hit");
 endmodule
```

## 検出範囲と根拠

遅延制御の式で、変数を含む目標値から `$realtime` またはそれを正の実数定数で割った値を引く形を調べます。差に実数定数を掛ける形も含みます。通常の数値計算や固定の遅延は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `divisor` | `1.0` |
| `multiplier` | `1.0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_time.cpp) · [回帰試験](../../../tests/test_ddr_time.py)

---

[← KL-TB-015](KL-TB-015.md) · [索引](README.md) · [KL-TB-017 →](KL-TB-017.md)
