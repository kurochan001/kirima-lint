# KL-RTL-047　末尾の次のアドレスと上限の比較

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#template)　／　`rtl` · `--check` · **助言**

8 ビットのアドレス空間で先頭 248、長さ 8 の範囲は 248〜255 です。和は末尾の次の値 256 になります。これを上限以上として拒否すると、最後のバイトが使えません。

![検出例 → 先頭 248、長さ 8 → 256 >= 256 → 拒否する。対照例 → 先頭 248、長さ 8 → 256 > 256 は偽 → 受け付ける。この例では範囲の末尾は 255 です。長さ 9 なら 256 にも書くため拒否します。](figures/KL-RTL-047.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [7:0] addr, input logic [3:0] len, output logic bad);
  logic [8:0] sum;
  assign sum = {1'b0, addr} + {5'd0, len};
  assign bad = sum >= 9'h100;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-047 --lang ja demo.sv
```

**4 行 20 列** に `KL-RTL-047` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 長さはバイト数 | 対照例のように上限を超えたときだけ拒否します。長さ 7、8、9 を続けて試します。 |
| 長さが最終オフセット | 和が最後に使うアドレスなら上限と等しい場合も範囲外です。長さの符号化を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,5 +1,5 @@
 module demo(input logic [7:0] addr, input logic [3:0] len, output logic bad);
   logic [8:0] sum;
   assign sum = {1'b0, addr} + {5'd0, len};
-  assign bad = sum >= 9'h100;
+  assign bad = sum > 9'h100;
 endmodule
```

## 検出範囲と根拠

別の幅の符号なし 2 信号をゼロ拡張して加算し、広い方より 1 ビット大きな変数に連続代入した後、最上位だけ 1 のリテラルと `>=` または左右逆の `<=` で比較する形です。比較も同じモジュールの連続代入で調べます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `addressBits` | `8` |
| `lengthBits` | `4` |
| `operator` | `">="` |
| `sum` | `"sum"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#template) · [実装](../../../src/template_address.cpp) · [回帰試験](../../../tests/test_template_address.py)

---

[← KL-RTL-046](KL-RTL-046.md) · [索引](README.md) · [KL-RTL-048 →](KL-RTL-048.md)
