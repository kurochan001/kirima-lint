# KL-RTL-044　最終ビートで全ビットが立つストローブ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

最終ビートを示す 1 ビットを 8 個複製して OR を取ると、最終ビートでは元のストローブがすべて 0 でもマスクが全ビット 1 になります。これをバイト書き込み許可に使うと、保持すべきデータが変化します。

![最終ビート → WSTRB = 03 → FF と OR → マスクは FF。そのまま渡す → WSTRB = 03 → 複製なし → マスクは 03。値は 16 進表記です。8 バイトのうち 2 バイトだけを更新したい例です。](figures/KL-RTL-044.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] wstrb, input logic wlast, output logic [7:0] mask);
  assign mask = wstrb | {8{wlast}};
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-044 --lang ja demo.sv
```

**2 行 25 列** に `KL-RTL-044` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| バイト単位の許可を維持する | 対照例では元のストローブを渡します。最終ビートで一部だけ有効、全バイト無効の両方を確認します。 |
| 別の目的のマスクを作る | 書き込み許可信号と区別し、全ビットを立てた値がメモリの更新に使われないことを確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [7:0] wstrb, input logic wlast, output logic [7:0] mask);
-  assign mask = wstrb | {8{wlast}};
+  assign mask = wstrb;
 endmodule
```

## 検出範囲と根拠

複数ビットの入力 WSTRB と、同じモジュールで同じチャネル接頭辞を持つ 1 ビットの WLAST を全幅に複製した式とのビット OR が対象です。左右どちらの順でも検査します。後段での用途は追いません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `last` | `"wlast"` |
| `strobe` | `"wstrb"` |
| `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4.12 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_bus.cpp) · [回帰試験](../../../tests/test_ddr_bus.py)

---

[← KL-RTL-043](KL-RTL-043.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
