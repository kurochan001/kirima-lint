# KL-RTL-005　組み合わせ処理で自分の更新前の値を読む

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

`q = q ^ x` では左辺を更新する前に右辺を読みます。`x=1` のとき、入ってきた `q` が 0 なら 1、1 なら 0 です。現在の入力だけから出力を一意に決められず、フィードバックを疑う箇所です。

![同じ x = 1 でも、右辺で読む q の値で計算結果が変わる。入る前は 0 → q = 0 → x = 1 → 0 XOR 1 = 1。入る前は 1 → q = 1 → x = 1 → 1 XOR 1 = 0。](figures/KL-RTL-005.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic x, output logic q);
  always_comb q = q ^ x;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-005 demo.sv
```

**2 行 19 列** に `KL-RTL-005` が 1 件（`advice`、終了値 `0`）。関連位置は代入先（2 行 15 列）、宣言（1 行 41 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 入力だけで計算する | 対照例は XOR の初期値を 0 に固定するため `q=x` と同じです。累積演算なら先頭で初期値を与えてから各項を処理します。 |
| 前サイクルの値を反転したい | 保持用のレジスタと次状態を分離します。反転のタイミングと初期値を決め、クロック動作として記述します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic x, output logic q);
-  always_comb q = q ^ x;
+  always_comb q = 1'b0 ^ x;
 endmodule
```

**確認方法**　同じ `x` に対して処理に入る直前の `q` を変えたとき、出力が変わることを要求しているかを見直します。

## 検出範囲と根拠

- **検出条件**　`always_comb` 先頭からの直列な単純代入で、先行する代入がない変数を自分の右辺で参照する形。指摘位置は読んだ側です。
- **対象外・限界**　条件分岐や部分代入をまたぐ推定。先に変数全体へ既定値を入れた形は対象外です。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| プロセスの種類 | `process` | `always_comb` |
| 対象の変数 | `variable` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2、10.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-003　暗黙の感度リストと代入漏れ](KL-RTL-003.md) · [KL-RTL-014　条件付き代入を飛ばした経路での読み出し](KL-RTL-014.md)

---

[← KL-RTL-004](KL-RTL-004.md) · [索引](README.md) · [KL-RTL-006 →](KL-RTL-006.md)
