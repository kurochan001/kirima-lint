# KL-RTL-043　VALID の否定による READY の駆動

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`rtl` · `--check` · **助言**

`wvalid` が 0 なら、例の連続代入は `room` が 0 でも `wready` に 1 を出力します。転送成立には VALID も必要です。待機中の READY の値を制約する設計かどうか、インターフェース仕様を確認します。

![否定項あり → VALID = 0 → room = 0 → この代入は 1。空き条件のみ → VALID = 0 → room = 0 → この代入は 0。どちらもこの時点では転送しません。待機中の出力値の違いを確認します。](figures/KL-RTL-043.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic wvalid, room, output logic wready);
  assign wready = !wvalid || room;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-043 --lang ja demo.sv
```

**2 行 19 列** に `KL-RTL-043` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 空きが必要 | 対照例では `room` に従います。アドレスの受理など必要な条件も別途確認します。 |
| 待機中は先に READY を出す | 待機中の出力値と、VALID から READY への組み合わせ経路が許されるかを個別に確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic wvalid, room, output logic wready);
-  assign wready = !wvalid || room;
+  assign wready = room;
 endmodule
```

## 検出範囲と根拠

モジュール直下で遅延のない連続代入を調べます。1 ビット出力 READY に対する、同じチャネルの 1 ビット入力 VALID の論理否定、またはそれを直接含む論理和が対象です。ほかのドライバを含む最終値は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `channel` | `"w"` |
| `ready` | `"wready"` |
| `valid` | `"wvalid"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_bus.cpp) · [回帰試験](../../../tests/test_ddr_bus.py)

---

[← KL-RTL-042](KL-RTL-042.md) · [索引](README.md) · [KL-RTL-044 →](KL-RTL-044.md)
