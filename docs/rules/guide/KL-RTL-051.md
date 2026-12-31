# KL-RTL-051　ビット単位の組み合わせループ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`rtl` · `--check` · **助言**

例の上位 3 ビットは 0 です。最下位ビットは `y[2:0]` が 0 なら 1、そうでなければ 0 になります。この式は自分で決めようとしている `y[0]` を比較に使います。

![帰還あり → y[0] を決める → y[2:0] を比較 → y[0] が必要。帰還なし → y[0] を決める → y[3:1] を比較 → 上位だけで決定。同じ信号を読んでもビットが違えば経路が戻らない場合があります](figures/KL-RTL-051.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(output wire [3:0] y);
  assign y = {3'd0, y[2:0] == 3'd0};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-051 --lang ja demo.sv
```

**2 行 21 列** に `KL-RTL-051` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 上位 3 ビットを調べたい | `y[3:1]` を読みます。この例では常に 0 なので、結果は 1 になります。 |
| 前の値を使いたい | レジスタなどで状態を明示します。クロックや初期化の仕様も必要です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(output wire [3:0] y);
-  assign y = {3'd0, y[2:0] == 3'd0};
+  assign y = {3'd0, y[3:1] == 3'd0};
 endmodule
```

## 検出範囲と根拠

同じモジュール直下の遅延なしの連続代入をビットごとに追います。定数の範囲選択や連結などが対象で、動的な添字や階層をまたぐ経路は追いません。幅や展開量に上限があります。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bit` | `0` |
| `cycleLength` | `1` |
| `signal` | `"y"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 10.3、11.5 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_rtl.cpp) · [回帰試験](../../../tests/test_series_rtl.py)

---

[← KL-RTL-050](KL-RTL-050.md) · [索引](README.md) · [KL-RTL-052 →](KL-RTL-052.md)
