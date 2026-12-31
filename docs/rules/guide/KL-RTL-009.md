# KL-RTL-009　packed 構造体と連結の境界ずれ

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

`{x,y}` は上位 4 ビットと下位 4 ビットです。受ける `tag` は上位 3 ビットなので `x[0]` は `data[4]` に入ります。`x=4'b0001, y=0` なら `tag=0, data=16` です。

![x[0] が境界を越え、data の最上位ビットに入る。](figures/KL-RTL-009.svg)

## 検出例

`demo.sv`

```systemverilog
typedef struct packed {
  logic [2:0] tag;
  logic [4:0] data;
} word_t;
module demo(input logic [3:0] x, y, output word_t z);
  assign z = {x, y};
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-009 demo.sv
```

**6 行 14 列** に `KL-RTL-009` が 1 件（`advice`、終了値 `0`）。関連位置は最初に幅が異なるフィールド（2 行 15 列）、代入先（6 行 10 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 各項が独立のフィールド | 対照例のように入力幅を 3 と 5 に合わせます。`'{tag:x, data:y}` と名前で書く場合も各値が表現範囲内か確認します。 |
| 外部形式が 4 ビットずつ | 入力幅を保ち、`tag=x[3:1]`、`data={x[0],y}` という変換を明示します。境界を越えるビットに意味があることを記録します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -4,3 +4,3 @@
 } word_t;
-module demo(input logic [3:0] x, y, output word_t z);
+module demo(input logic [2:0] x, input logic [4:0] y, output word_t z);
   assign z = {x, y};
```

**確認方法**　境界の両側にある `x[1]` と `x[0]` を片方ずつ立て、変化するフィールドを確認します。

## 検出範囲と根拠

- **検出条件**　packed 構造体とビット連結で全幅、フィールド数と要素数が一致し、対応する幅に差がある場合。`parts` が各境界を示します。
- **対象外・限界**　名前付き代入パターンや単なるベクタへの代入。幅が等しくてもフィールドの取り違えは残り得ます。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| フィールド名 | `parts[0].field` | `tag` |
| フィールド幅 | `parts[0].fieldWidth` | `3` |
| 連結した要素の幅 | `parts[0].operandWidth` | `4` |
| フィールド名 | `parts[1].field` | `data` |
| フィールド幅 | `parts[1].fieldWidth` | `5` |
| 連結した要素の幅 | `parts[1].operandWidth` | `4` |
| 信号幅 | `width` | `8` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.2、10.9、11.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-008　packed ベクタの添字方向の違い](KL-RTL-008.md) · [KL-RTL-010　ストリーミング連結の幅未指定整数](KL-RTL-010.md)

---

[← KL-RTL-008](KL-RTL-008.md) · [索引](README.md) · [KL-RTL-010 →](KL-RTL-010.md)
