# KL-TB-046　時刻 0 のクロック初期化で生じるエッジ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

初期値のない `logic` は `x` で始まります。`initial` の中で 0 を代入すると `x` から 0 への変化になり、`negedge` として数えられます。待つ側の処理が先に始まっているかどうかで結果が変わるため、シミュレータによって回数が 1 回ずれることがあります。

![initial で代入 → 初めは x → x → 0 → 余分な negedge。宣言で初期化 → 初めから 0 → 変化なし → 周期どおり。宣言の初期値は処理の開始前に決まり、エッジになりません](figures/KL-TB-046.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  logic clk;
  int count;
  initial begin
    clk = 0;
    forever #5 clk = ~clk;
  end
  always @(negedge clk) count++;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-046 --lang ja demo.sv
```

**5 行 5 列** に `KL-TB-046` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 時刻 0 にエッジを作らない | `logic clk = 0;` のように宣言で初期化するか、2 値の `bit` を使います。 |
| 時刻 0 のエッジも使う | 待つ側が必ず先に始まるとは限りません。最初の動作は、リセットなど別の条件で始めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,8 +1,7 @@
 module demo;
-  logic clk;
+  logic clk = 0;
   int count;
   initial begin
-    clk = 0;
     forever #5 clk = ~clk;
   end
   always @(negedge clk) count++;
```

## 検出範囲と根拠

宣言に初期値がない 1 ビットの 4 値変数を、同じモジュールで反転させてクロックにしている場合を調べます。`initial` が時刻 0 に 0 を代入して別の処理が最初に `negedge` を待つ、または 1 を代入して `posedge` を待つ組み合わせを報告します。先に別の待ちがある処理と、別のモジュールの処理は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `clock` | `"clk"` |
| `edge` | `"negedge"` |
| `value` | `0` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.8、9.4.2 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_process.cpp) · [回帰試験](../../../tests/test_issues_process.py)

---

[← KL-TB-045](KL-TB-045.md) · [索引](README.md) · [KL-TB-047 →](KL-TB-047.md)
