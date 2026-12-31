# KL-RTL-026　非同期リセット分岐で可変信号を取り込む

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **助言**

`rst_n` が下がると `seed` を取り込み、Low のままクロックが立つたびにも `seed` を取り込みます。一方、`seed` だけが変わると処理は起動しません。一定値に戻すリセットとも、入力に追従するラッチとも異なる動きです。

![リセットをかけた後で seed が変化。次のクロックでも rst_n は 0。信号をロード → rst_n ↓ で q = 1 → seed が 0 に変化 → clk ↑ で q = 0。定数クリア → rst_n ↓ で q = 0 → seed が 0 に変化 → clk ↑ で q = 0。](figures/KL-RTL-026.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, seed, d, output logic q);
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) q <= seed;
    else q <= d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-026 demo.sv
```

**3 行 22 列** に `KL-RTL-026` が 1 件（`advice`、終了値 `0`）。関連位置は非同期制御（3 行 10 列）、通常時の代入（4 行 10 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 既知値へ戻す | 対照例のように固定値を使います。起動ごとに異なる初期値が必要なら、それをいつ供給するかを別に決めます。 |
| 外部から初期データをロードする | リセット解除後の同期ロードを検討します。非同期ロードが必須なら対応するセル、入力の安定条件と制約を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   always_ff @(posedge clk or negedge rst_n)
-    if (!rst_n) q <= seed;
+    if (!rst_n) q <= 1'b0;
     else q <= d;
```

**確認方法**　リセットをかけた直後に `seed` を変え、次のクロックまでとその直後について期待値を分けて考えます。

## 検出範囲と根拠

- **検出条件**　非同期制御のエッジと条件が一致する単純な分岐で、同じレジスタへ制御時と通常時で別の信号を代入する形。`asyncInput` と `dataInput` が入力を区別します。
- **対象外・限界**　定数リセット、同期リセット、自己保持。使える記憶素子や `seed` の安定期間は調べません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 非同期制御時の入力 | `asyncInput` | `seed` |
| クロック | `clock` | `clk` |
| 非同期制御信号 | `control` | `rst_n` |
| 通常時の入力 | `dataInput` | `d` |
| 対象レジスタ | `register` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4、9.4.2、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-013　非同期リセットで一部のレジスタだけを初期化](KL-RTL-013.md) · [KL-RTL-016　非同期リセットのエッジと条件の不一致](KL-RTL-016.md)

---

[← KL-RTL-025](KL-RTL-025.md) · [索引](README.md) · [KL-RTL-027 →](KL-RTL-027.md)
