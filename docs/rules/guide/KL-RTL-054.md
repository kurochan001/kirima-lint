# KL-RTL-054　2 値への変換で失う高インピーダンス

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`rtl` · `--check` · **助言**

`enable` が 0 のとき、条件演算子は Z を選びます。代入先が `bit` だと Z は 0 に変わるため、後段は解放と Low 駆動を区別できません。

![2 値 → enable = 0 → Z を選ぶ → drive = 0。4 値 → enable = 0 → Z を選ぶ → drive = Z。Z は出力を解放する指定です。0 の駆動とはバスに与える効果が異なります。](figures/KL-RTL-054.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic enable, data, output bit drive);
  assign drive = enable ? data : 1'bz;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-054 --lang ja demo.sv
```

**2 行 34 列** に `KL-RTL-054` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 三状態を表す | 4 値のネットを使います。複数ドライバがあれば、解放時に別のドライバが決める値も確認します。 |
| 内部信号を 2 値で扱う | データとは別に出力イネーブルを伝え、実際の端子で Z を生成します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
-module demo(input logic enable, data, output bit drive);
+module demo(input logic enable, data, output wire drive);
   assign drive = enable ? data : 1'bz;
 endmodule
```

## 検出範囲と根拠

条件が動的な三項演算子で、片側のビットがすべて Z のリテラルであり、2 値の信号へ代入する場合を調べます。明示的に 2 値へキャストする場合や X だけの枝は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `highImpedanceBranch` | `"false"` |
| `target` | `"drive"` |
| `width` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.11.2、11.4.11 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_arith.cpp) · [回帰試験](../../../tests/test_verify_arith.py)

---

[← KL-RTL-053](KL-RTL-053.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
