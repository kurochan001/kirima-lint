# KL-RTL-027　明示した感度リストの入力漏れ

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **助言**

`sel=0` なら式の答えは `e` です。ところが `always @(sel or d)` は `e` の変化で起動しません。`e` が 0 から 1 になっても、次に `sel` か `d` が変わるまで古い `q` を観測し得ます。

![sel = 0、最初の q = 0。明示リストの処理は d の変化でようやく更新する。](figures/KL-RTL-027.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic sel, d, e, output logic q);
  always @(sel or d) q = sel ? d : e;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-027 demo.sv
```

**2 行 36 列** に `KL-RTL-027` が 1 件（`advice`、終了値 `0`）。関連位置は感度リスト（2 行 11 列）、リストにない信号の宣言（1 行 33 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 組み合わせ動作 | 対照例の `always_comb` を検討します。時刻 0 での実行や別の書き手の制限もあるため、既存の起動条件を確認します。 |
| 特定イベントでだけサンプルする | トリガーと保持の仕様を書き出します。感度リストに全入力を足すと不要な時刻にも値が変わります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic sel, d, e, output logic q);
-  always @(sel or d) q = sel ? d : e;
+  always_comb q = sel ? d : e;
 endmodule
```

**確認方法**　`sel=0` で `e` だけ、`sel=1` で `d` だけを動かします。複数の入力を同時に動かす試験では漏れが隠れます。

## 検出範囲と根拠

- **検出条件**　明示したレベル感度リストと、単一のブロッキング代入または同じ代入先の `if/else` が読む信号を照合します。`missing` が漏れた入力です。
- **対象外・限界**　エッジ指定、`@*`、関数呼び出し、読み出しと無関係なトリガーを含む形。複雑なイベントの意図は扱いません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 不足する信号 | `missing` | `e` |
| 代入先 | `target` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2、9.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-002　変数の宣言時初期化と連続代入](KL-RTL-002.md) · [KL-RTL-003　暗黙の感度リストと代入漏れ](KL-RTL-003.md)

---

[← KL-RTL-026](KL-RTL-026.md) · [索引](README.md) · [KL-RTL-028 →](KL-RTL-028.md)
