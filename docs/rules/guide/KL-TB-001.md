# KL-TB-001　未知値で不一致を見逃す比較

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · 既定 · **警告**

`got=8'b0000000x`、`exp=0` のとき、既知のビットでは不一致がなく、`got != exp` は X です。`if` は真の処理に進まず、比較したつもりでも `$error` が呼ばれません。既知の桁にも差がある場合は真と決まることがあります。

![既知ビットはすべて同じ。最下位の X と 0 だけが違う例。論理不等 → 0000000X → != 00000000 → X → エラーを呼ばない。ケース不等 → 0000000X → !== 00000000 → 1 → エラーを呼ぶ。](figures/KL-TB-001.svg)

比較する 1 桁を抜き出し、他の桁はすべて既知で一致しているとします。

| 観測と期待 | `!=` の結果 | `!==` の結果 | 未知値を禁じる場合 |
|---|---|---|---|
| 0 と 0 | 0 | 0 | 合格 |
| 1 と 0 | 1 | 1 | 失敗 |
| X と 0 | X | 1 | 失敗 |
| X と X | X | **0** | 失敗 |
| X と Z | X | 1 | 失敗 |

## 検出例

`demo.sv`

```systemverilog
module compare;
  task automatic check(input logic [7:0] got, exp);
    if (got != exp) $error("mismatch");
  endtask
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja demo.sv
```

**3 行 9 列** に `KL-TB-001` が 1 件（`warning`、終了値 `1`）。関連位置は4 値オペランドの宣言（2 行 42 列）、4 値オペランドの宣言（2 行 47 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| X/Z も記号として比較する | 対照例の `!==` は対応する桁が同じ X 同士なら偽です。意図的に未知を返す参照モデルの比較に向きます。 |
| 未知を一切許さない | 先に `$isunknown({got, exp})` でどちらかの未知をエラーにし、両方が既知のとき値を比較します。2 値型への変換は未知の情報を失います。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   task automatic check(input logic [7:0] got, exp);
-    if (got != exp) $error("mismatch");
+    if (got !== exp) $error("mismatch");
   endtask
```

**確認方法**　観測側だけ X、期待側だけ X、同じ桁が両方 X、X と Z の 4 組に対して、失敗させたい組を先に決めます。

## 検出範囲と根拠

- **検出条件**　4 値整数を含む `!=` が条件全体で、真側が直接 `$error` または `$fatal` を呼ぶ形。1〜32 ビットの同幅の単純な別信号などでは `example` に具体的な値も示します。
- **対象外・限界**　2 値同士、`!==`、直前の早期 return などで必要な全ビットが既知と確認できる経路。途中の書き込みや副作用があると除外できない場合があります。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 左辺の値 | `example.leftValue` | `8'b0000000x` |
| 左辺 | `example.lhs` | `got` |
| 演算結果 | `example.result` | `1'bx` |
| 右辺 | `example.rhs` | `exp` |
| 右辺の値 | `example.rightValue` | `8'b00000000` |
| 4 値を含むか | `fourState` | `true` |
| 左辺の型 | `leftType` | `logic[7:0]` |
| 演算子 | `operator` | `!=` |
| 右辺の型 | `rightType` | `logic[7:0]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4、12.4、21 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#kl-tb-001) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_cli.py)

## 関連規則

[KL-RTL-029　X/Z を含む定数との論理等値比較](KL-RTL-029.md) · [KL-TB-007　ワイルドカード比較の左右逆転](KL-TB-007.md)

---

[← KL-SYNTH-003](KL-SYNTH-003.md) · [索引](README.md) · [KL-TB-002 →](KL-TB-002.md)
