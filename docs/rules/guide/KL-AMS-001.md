# KL-AMS-001　AMS ブリッジの名前衝突

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

SystemVerilog では `Sense` と `sENSe` を別々に宣言できます。kirimasim-ams のブリッジは ASCII の大文字と小文字を区別せずに検索するため、この 2 信号を名前だけで区別できません。

![名前が衝突 → Sense と sENSe → 両方とも sense → 検索先が曖昧。別名を使用 → Sense と sense_aux → 異なる検索名 → 個別に選択。比較するのは同じモジュール直下の信号同士です](figures/KL-AMS-001.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  reg Sense, sENSe;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-AMS-001 --lang ja demo.sv
```

**2 行 14 列** に `KL-AMS-001` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 両方を接続したい | 大文字小文字以外にも区別できる名前を付け、ネットリスト側の参照も合わせます。 |
| AMS と無関係な信号 | AMS 接続の検査が必要な範囲だけで本規則を有効にします。通常の SystemVerilog では合法です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo;
-  reg Sense, sENSe;
+  reg Sense, sense_aux;
 endmodule
```

## 検出範囲と根拠

同一モジュール直下の 1 ビットのネットと変数が対象です。ネットリストと `+ams_scope` の内容は検査しません。実際にブリッジに使うスコープで候補を確認してください。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `lookupKey` | `"sense"` |
| `name` | `"sENSe"` |
| `otherName` | `"Sense"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 5.6 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_ams.cpp) · [回帰試験](../../../tests/test_series_ams.py)

---

[← KL-COV-013](KL-COV-013.md) · [索引](README.md)
