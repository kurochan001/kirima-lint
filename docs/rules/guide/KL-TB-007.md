# KL-TB-007　ワイルドカード比較の左右逆転

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--check` · **助言**

`==?` と `!=?` は右辺の X、Z、? の桁を照合から除外します。`4'b1?01 ==? x` では左の ? はマスクとして働きません。`x=4'b1001` で他の桁が一致しても結果は X になり得ます。

![x ==? 4'b1?01 では、左から 2 桁目だけを照合から外す。](figures/KL-TB-007.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [3:0] x);
  initial if (4'b1?01 ==? x) $display("match");
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-TB-007 demo.sv
```

**2 行 23 列** に `KL-TB-007` が 1 件（`advice`、終了値 `0`）。関連位置はX/Z を含むリテラル（2 行 15 列）、右辺の宣言（1 行 31 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 2 桁目を無視して照合する | 対照例の `x ==? 4'b1?01` なら 1001 と 1101 の両方が一致します。反対に 1000 は最下位が違うため不一致です。 |
| 未知の入力を失敗にする | マスクで無視する部分を含めて未知を禁じるか決めます。必要なら比較前に `$isunknown(x)` を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic [3:0] x);
-  initial if (4'b1?01 ==? x) $display("match");
+  initial if (x ==? 4'b1?01) $display("match");
 endmodule
```

**確認方法**　無視する桁と照合する桁をそれぞれ反転させます。右辺に X/Z を含む可変値を置くと無視する桁も変わる点に注意します。

## 検出範囲と根拠

- **検出条件**　左辺が未知桁を含むリテラル、右辺が名前のワイルドカード比較。`maskSide` がマスクとして働く側です。
- **対象外・限界**　マスクを右辺に置いた形、未知桁のない左リテラル。比較対象の実行時の未知値は追いません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| マスクとして働く側 | `maskSide` | `right` |
| 演算子 | `operator` | `==?` |
| 右オペランド | `rightOperand` | `x` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#tb-options) · [実装](../../../src/tb_optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-TB-001　未知値で不一致を見逃す比較](KL-TB-001.md) · [KL-RTL-029　X/Z を含む定数との論理等値比較](KL-RTL-029.md)

---

[← KL-TB-006](KL-TB-006.md) · [索引](README.md) · [KL-TB-008 →](KL-TB-008.md)
