# KL-RTL-008　packed ベクタの添字方向の違い

[全 50 規則](README.md) · [用語](README.md#glossary) · [組み合わせ回路・型・ビット配置](README.md#types)　／　`rtl` · `--check` · **助言**

ベクタ全体の代入では左端が最上位です。`a[0:7]` の `a[0]` は `b[7:0]` の `b[7]` に移ります。幅も数値も一致するため、ビット番号で信号の意味を決めていると反転に気付きにくくなります。

![同じ縦列が対応するビット。a[0] は b[7]、a[7] は b[0] に届く。](figures/KL-RTL-008.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic [0:7] a, output logic [7:0] b);
  assign b = a;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-008 demo.sv
```

**2 行 14 列** に `KL-RTL-008` が 1 件（`advice`、終了値 `0`）。関連位置は代入元の宣言（1 行 31 列）、代入先の宣言（1 行 53 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 添字番号をそろえる | 対照例は出力の宣言を変更します。外部仕様で範囲が固定なら、各 `b[i]` に `a[i]` を接続する処理を明示します。 |
| 数値として渡す | 全体代入を維持できます。仕様に「送信の 0 番は受信の 7 番」と書き、境界での対応を共有します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,2 +1,2 @@
-module demo(input logic [0:7] a, output logic [7:0] b);
+module demo(input logic [0:7] a, output logic [0:7] b);
   assign b = a;
```

**確認方法**　`a[0]` と `a[7]` だけを順に 1 にします。全 0、全 1、左右対称のパターンでは逆順を区別できません。

## 検出範囲と根拠

- **検出条件**　向きが異なる同じ幅の単純な packed ベクタ同士の代入。`sourceRange` と `targetRange` は宣言の左端、右端の順です。
- **対象外・限界**　部分選択、同じ向きの範囲、unpacked 配列。通信の送出順やバイト順は推定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 代入元 | `source` | `a` |
| 代入元の範囲 | `sourceRange` | `[0, 7]` |
| 代入先 | `target` | `b` |
| 代入先の範囲 | `targetRange` | `[7, 0]` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.4、10、11.5.1 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-options) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-RTL-009　packed 構造体と連結の境界ずれ](KL-RTL-009.md) · [KL-RTL-030　添字が狭くて選べないビット](KL-RTL-030.md)

---

[← KL-RTL-007](KL-RTL-007.md) · [索引](README.md) · [KL-RTL-009 →](KL-RTL-009.md)
