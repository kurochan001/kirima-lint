# KL-TB-008　ファイル順による時間単位・精度の変化

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--time-order` · **助言**

一つのコンパイル単位で `a.sv`、`b.sv` を読んでから `demo.sv` を読むと、直前の時間指定は 10 ns / 1 ns です。順序を逆にすると 1 ns / 1 ps になります。単位のない `#1` の待ち時間は 10 倍違います。

![同じ demo.sv の #1。直前の時間指定は同じコンパイル単位で決まる。元の順序 → a.sv  1 ns → b.sv  10 ns → demo.sv  10 ns。比較順序 → b.sv  10 ns → a.sv  1 ns → demo.sv  1 ns。](figures/KL-TB-008.svg)

## 検出例

同じディレクトリに次の 3 ファイルを用意します。リスト内のパスはリストの場所を基準に解決します。

```sh
printf '%s\n' '`timescale 1ns/1ps' > a.sv
printf '%s\n' '`timescale 10ns/1ns' > b.sv
printf '%s\n' b.sv a.sv demo.sv > alternate.f
```

`demo.sv`

```systemverilog
module demo;
  initial #1 $display("tick");
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --single-unit a.sv b.sv --time-order alternate.f demo.sv
```

**2 行 11 列** に `KL-TB-008` が 1 件（`advice`、終了値 `0`）。関連位置はモジュールの宣言（1 行 8 列）、元の設定（b.sv 1 行 1 列）、比較先の設定（a.sv 1 行 1 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| モジュールの時間尺度を固定する | 対照例のようにモジュールの冒頭で `timeunit` と `timeprecision` を両方指定します。小数遅延の丸めと既存のタイムアウトを確認します。 |
| 特定の待ち時間だけを固定する | `#1ns` のように単位を与えます。周囲の時間精度による丸めは別に残るので、必要な最小の時間刻みも明記します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,2 +1,4 @@
 module demo;
+  timeunit 1ns;
+  timeprecision 1ps;
   initial #1 $display("tick");
```

**確認方法**　リストは同一のファイル集合にし、順序だけを変更します。判定対象から外れた遅延がないか、両方の母数と照合数を比べます。

## 検出範囲と根拠

- **検出条件**　`tb` 専用の `--time-order` で、同じファイルを別順にしたリストと、位置・階層が対応する遅延を照合します。`primary` と `alternate` は時間単位と精度の組です。
- **対象外・限界**　ゼロ、単位付きの値、式、対応先が曖昧な遅延。比較側の解析失敗は未完了です。`timingComparison.matchedSites` も確認します。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 比較順の単位・精度 | `alternate` | `1ns / 1ps` |
| 遅延リテラル | `delay` | `1` |
| 所属モジュール | `module` | `demo` |
| 元の順序の単位・精度 | `primary` | `10ns / 1ns` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 3.14、9.4、22 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#time-order) · [実装](../../../src/timing.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-SYNTH-001　RTL プロセス内の遅延指定](KL-SYNTH-001.md) · [KL-TB-004　並列呼び出しで共有される static task の引数](KL-TB-004.md)

---

[← KL-TB-007](KL-TB-007.md) · [索引](README.md) · [KL-TB-009 →](KL-TB-009.md)
