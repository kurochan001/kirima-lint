# KL-SYNTH-003　RTL からのファイル入出力

[全 50 規則](README.md) · [用語](README.md#glossary) · [合成方針](README.md#synth)　／　`rtl` · `--synthesis portable` · **警告**

`$fdisplay` の出力先はシミュレーション環境が管理します。設計の起動を記録するだけなら、ファイル出力を取り除いても `q` の論理は同じです。ファイルから読み込んだ値で回路を駆動する場合には入力経路の設計が必要です。

![データを処理する経路と、観測結果を記録する経路を分ける。記録の処理 → initial → $fdisplay → ログに start。データ処理 → clk ↑ → 入力 d を取得 → 出力 q を更新。](figures/KL-SYNTH-003.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, d, output logic q);
  always_ff @(posedge clk) q <= d;
  initial $fdisplay(1, "start");
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --synthesis portable demo.sv
```

**3 行 11 列** に `KL-SYNTH-003` が 1 件（`warning`、終了値 `1`）。関連位置はRTL プロセス（3 行 3 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 観測用のログ | 対照例はログを除いた最小 RTL です。記録が必要なら観測信号とサンプルのタイミングを TB 側で定めます。 |
| 動作に必要なデータ | 外部ポート、初期化済みのメモリ、ホストからのロードなど、供給手段を決めます。読み込み失敗時の動作も定義します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,2 @@
   always_ff @(posedge clk) q <= d;
-  initial $fdisplay(1, "start");
 endmodule
```

**確認方法**　ファイルが一切ない場合に失われる情報を列挙し、観測だけの情報と回路の入力値を分けます。

## 検出範囲と根拠

- **検出条件**　`portable` 方針で RTL 本体の `$fopen`、`$fclose`、`$fwrite`、`$fdisplay`、`$fscanf`、`$fread`、`$fgets`、`$fgetc`、`$fflush`、`$fseek`、`$ftell`、`$feof`、`$ferror` を調べます。
- **対象外・限界**　タスクの内部やリスト外の操作。`$readmemh` などの初期化方法の対応可否を一律に決めません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 対象の構文 | `construct` | `$fdisplay` |
| 合成方針 | `policy` | `portable` |
| プロセスの種類 | `process` | `Initial` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 21 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-defaults) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_rtl.py)

## 関連規則

[KL-SYNTH-001　RTL プロセス内の遅延指定](KL-SYNTH-001.md) · [KL-SYNTH-002　RTL 内の動的配列・クラス生成](KL-SYNTH-002.md) · [KL-TB-002　exists() の 1 ビット相当の結果を長く表示](KL-TB-002.md)

---

[← KL-SYNTH-002](KL-SYNTH-002.md) · [索引](README.md) · [KL-TB-001 →](KL-TB-001.md)
