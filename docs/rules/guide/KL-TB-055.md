# KL-TB-055　集合に書いた X と Z

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#constant)　／　`tb` · `--check` · **助言**

`inside` は、集合に書いた X と Z のビットを比べません。`data inside {8'h00, 'x}` は「0 か X」ではなく、どの値でも成立します。この式を使うアサーションは失敗しません。

!['x を入れる → data = 5A → inside {8'h00, 'x} → 一致して合格。$isunknown → data = 5A → 0 か X かを調べる → 不一致で失敗。16 進表記。集合に書いた X はどの値とも一致するので、5A でも検査に通ります](figures/KL-TB-055.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, we, input logic [7:0] data);
  idle: assert property (
    @(posedge clk) !we |-> data inside {8'h00, 'x});
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-055 --lang ja demo.sv
```

**3 行 48 列** に `KL-TB-055` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 値が X でもよいことを示す | `$isunknown` を使います。1 ビットでも X か Z があれば真になります。全ビットが X の場合だけを調べるなら `data === 'x` と書きます。 |
| 一部の桁を比べない | `8'b0000_????` のように `?` で書きます。X を調べる意図ではないことが伝わり、指摘もなくなります。 |
| case の残りをすべて受ける | `'x` ではなく `default` を使います。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,4 +1,4 @@
 module demo(input logic clk, we, input logic [7:0] data);
   idle: assert property (
-    @(posedge clk) !we |-> data inside {8'h00, 'x});
+    @(posedge clk) !we |-> data === 8'h00 || $isunknown(data));
 endmodule
```

## 検出範囲と根拠

`inside` の集合と `case … inside` の項目のうち、定数として値が決まるものを調べます。パラメーターに入れた X も対象です。全ビットが X か Z なら `matches` は `all` で、必ず一致します。一部の桁だけが X なら `partial` です。`ignoredBits` は比べないビット数です。

`?` は Z と同じ値なので、`?` や `z` だけで書いた数値は除きます。`'z` は指摘します。範囲 `[a:b]`、左辺の X、`casez`、`casex` は対象外です。`==?` の左右を逆にした形は [KL-TB-007](KL-TB-007.md) が調べます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `construct` | `"inside"` |
| `ignoredBits` | `8` |
| `matches` | `"all"` |
| `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.13、12.5.4 節 · [検証例](../../EVALUATION.ja.md#constant) · [実装](../../../src/constant_checks.cpp) · [回帰試験](../../../tests/test_constant_checks.py)

---

[← KL-TB-054](KL-TB-054.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
