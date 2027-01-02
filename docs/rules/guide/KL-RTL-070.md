# KL-RTL-070　広げてから反転する ~ の比較

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#constant)　／　`rtl` · `--check` · **助言**

`~` は、比較の相手に合わせて値を広げた後に働きます。幅のない `0` は 32 ビットなので、`~cnt == 0` は 8 ビットの `cnt` を 32 ビットに広げてから反転します。上位の 24 ビットが必ず 1 になり、`cnt` がどの値でも 0 と等しくなりません。

![~cnt == 0 → cnt = FF → ~ → FFFFFF00 → == 0 は偽。~cnt == 8'd0 → cnt = FF → ~ → 00 → == 8'd0 は真。16 進表記。0 は 32 ビットなので、cnt も 32 ビットに広げてから反転します](figures/KL-RTL-070.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] cnt, output logic full);
  assign full = (~cnt == 0);
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-070 --lang ja demo.sv
```

**2 行 18 列** に `KL-RTL-070` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| すべてのビットが 1 かを調べる | `~cnt == 8'd0`、`~cnt == '0`、`&cnt` のどれかにします。幅がパラメーターで変わる場合は、後の 2 つなら書き直さずに済みます。 |
| 反転した値を別の値と比べる | 相手を同じ幅にします。幅を変えられない場合は、`(~cnt & 8'hff)` のように上位を消します。 |
| 0 でないことを調べる | `~` は不要です。`cnt != 0` または `\|cnt` と書きます。`~cnt != 0` は常に真になります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [7:0] cnt, output logic full);
-  assign full = (~cnt == 0);
+  assign full = (~cnt == 8'd0);
 endmodule
```

## 検出範囲と根拠

`~` の前に値が 0 で拡張され、その上位のビットだけで比較の結果が決まる場合を調べます。対象の演算子は `==`、`!=`、`===`、`!==` と大小比較です。`&`、`|`、`^` とキャストを通る値も追います。`(~cnt | b) == 0` は指摘し、上位を消す `(~cnt & 15) == 0` は除きます。`?:` は、選ばれ得るすべての値で上位のビットが同じときに追います。`~(en ? cnt : 0) == 0` は指摘し、`(en ? ~cnt : 0) == 0` は除きます。

結果が相手の値で変わる比較、両辺とも `~` の比較、上位を 1 にした定数との比較、符号拡張になる比較は除きます。加減算、シフト、連結を通る値は追いません。`result` は比較の結果です。オペランドに X か Z があると、大小比較の結果は X になります。条件に `~` だけを書く形は [KL-RTL-028](KL-RTL-028.md) が調べます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `comparisonWidth` | `32` |
| `operandWidth` | `8` |
| `operator` | `"=="` |
| `result` | `false` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.5、11.4.8、11.6.1 節 · [検証例](../../EVALUATION.ja.md#constant) · [実装](../../../src/constant_checks.cpp) · [回帰試験](../../../tests/test_constant_checks.py)

---

[← KL-RTL-069](KL-RTL-069.md) · [索引](README.md) · [KL-RTL-071 →](KL-RTL-071.md)
