# KL-TB-014　時刻を実数で往復してから整数化

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`tb` · `--check` · **助言**

長時間のシミュレーションでは実数での単位換算に丸めが入ります。例えば 4,500,000,000,000,021 ps を倍精度で 1000.0 で割って掛けると、元の値より 0.5 ps 大きくなり、整数へのキャストで 1 ps ずれます。

![実数で往復 → 整数の時刻 → ÷ 1000.0 と × 1000.0 → 端数が残り得る。整数で取得 → 単位と精度は 1 ps → $time を取得 → ps の整数値。換算の途中で失った精度は、最後に整数型へキャストしても戻りません。](figures/KL-TB-014.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  timeunit 1ps;
  timeprecision 1ps;
  longint now;
  initial now = longint'($realtime / 1000.0 * 1000.0);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-014 --lang ja demo.sv
```

**5 行 17 列** に `KL-TB-014` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 整数の ps を記録する | 例では単位と精度がともに 1 ps なので、対照例のように `$time` を使えます。値域も確認します。 |
| 単位より細かい値を扱う | `$time` は現在の時間単位に丸められます。必要な精度の単位を定め、丸めを行う場所を決めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,5 +2,5 @@
   timeunit 1ps;
   timeprecision 1ps;
   longint now;
-  initial now = longint'($realtime / 1000.0 * 1000.0);
+  initial now = longint'($time);
 endmodule
```

## 検出範囲と根拠

`$realtime` を 1 以外の正の実数定数で割り、同じ値を掛けた結果を明示的に整数型へキャストする式を検査します。変数による倍率や実数のままの保存は対象外です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `castWidth` | `64` |
| `divisor` | `1000.0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 20.3 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_time.cpp) · [回帰試験](../../../tests/test_ddr_time.py)

---

[← KL-TB-013](KL-TB-013.md) · [索引](README.md) · [KL-TB-015 →](KL-TB-015.md)
