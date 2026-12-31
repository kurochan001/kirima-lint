# KL-RTL-007　入力ポートのネットと変数

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

`logic` はデータ型を指定します。例の `input logic a, b` では種別が省略され、通常の既定設定では入力はネットとして解釈されます。名前に続けて書いた `b` も同じ宣言を引き継ぎます。

![方向・データ型・ポート種別を区別して宣言を読む。種別を省略 → input → logic a → 既定のネット。変数を明示 → input → var logic a → 変数。](figures/KL-RTL-007.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic a, b, output logic q);
  assign q = a & b;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-007 demo.sv
```

**1 行 25 列** に `KL-RTL-007` が 1 件（`advice`、終了値 `0`）。関連位置は入力の宣言（1 行 13 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 配線として接続する | 対照例の `input wire logic` でネットとデータ型を両方示します。この例では実効種別を保ちます。 |
| 変数ポートを要求する | `input var logic` を検討します。種別変更で接続や書き込みの制約が変わるため、上位階層の接続も調べます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,2 +1,2 @@
-module demo(input logic a, b, output logic q);
+module demo(input wire logic a, b, output logic q);
   assign q = a & b;
```

**確認方法**　入力と出力を一括置換する前に方向ごとの宣言を確認します。出力でデータ型を明記した場合には入力と同じ省略規則を仮定できません。

## 検出範囲と根拠

- **検出条件**　ANSI 形式の入力宣言で方向を明記し、ネットか変数かを省略した箇所。`type` と `effectiveKind` は別の情報です。
- **対象外・限界**　種別を示した宣言、旧形式のポート宣言。方向や種別を継承する後続名には同じ助言を繰り返しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 省略時の実効種別 | `effectiveKind` | `net` |
| 入力ポート | `port` | `a` |
| 宣言型 | `type` | `logic` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6、23.2.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-018　位置指定で入れ替わった入力ポート](KL-RTL-018.md) · [KL-RTL-002　変数の宣言時初期化と連続代入](KL-RTL-002.md)

---

[← KL-RTL-006](KL-RTL-006.md) · [索引](README.md) · [KL-RTL-008 →](KL-RTL-008.md)
