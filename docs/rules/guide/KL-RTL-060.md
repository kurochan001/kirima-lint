# KL-RTL-060　関数の中だけで読む信号

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`rtl` · `--check` · **助言**

連続代入と `always @*` は、式に現れる信号の変化で再評価されます。関数の本体で直接読む信号は対象に入りません。その信号だけが変わると、シミュレーションの出力は古い値のままです。

![引数は data のみ の場合は 0 → 0　古い値 → 1。mask も引数 の場合は 0 → 1 → 1。data の最下位ビットは常に 1 です。Icarus Verilog で実行した値です。](figures/KL-RTL-060.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [3:0] data, mask, output wire any);
  function automatic logic hit(input logic [3:0] value);
    return |(value & mask);
  endfunction
  assign any = hit(data);
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-060 --lang ja demo.sv
```

**5 行 16 列** に `KL-RTL-060` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 関数の結果が信号に依存する | 読む信号をすべて引数で渡します。関数の入力が呼び出し側から分かるようになります。 |
| 関数の形を変えたくない | `always_comb` から呼び出します。関数の中で読む信号も再評価の対象になります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,6 +1,6 @@
 module demo(input logic [3:0] data, mask, output wire any);
-  function automatic logic hit(input logic [3:0] value);
-    return |(value & mask);
+  function automatic logic hit(input logic [3:0] value, enable);
+    return |(value & enable);
   endfunction
-  assign any = hit(data);
+  assign any = hit(data, mask);
 endmodule
```

## 検出範囲と根拠

連続代入、ネット宣言の初期値、`always @*` から呼ぶ関数を、関数が呼ぶ別の関数まで調べます。同じ式や手続きでもその信号を読む場合、`initial` だけで設定する表、`always_comb`、クロック同期の処理は対象外です。1 つの手続きにつき 1 件にまとめます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `context` | `"assign"` |
| `functions` | `["hit"]` |
| `signals` | `["mask"]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2.1、9.2.2.2.2、10.3.2 · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_process.cpp) · [回帰試験](../../../tests/test_handbook_rtl.py)

---

[← KL-RTL-059](KL-RTL-059.md) · [索引](README.md) · [KL-RTL-061 →](KL-RTL-061.md)
