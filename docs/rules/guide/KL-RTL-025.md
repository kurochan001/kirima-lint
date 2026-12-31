# KL-RTL-025　同じレジスタへのノンブロッキング代入の重複

[全 50 規則](README.md) · [用語](README.md#glossary) · [更新順・条件・添字](README.md#updates)　／　`rtl` · `--check` · **助言**

同じ `begin/end` で `q <= d`、`q <= e` の順に実行すると、更新もその順で行われます。`d=1, e=0` なら最後の `q` は 0 です。文を 2 行書いても、データがクロックを 2 回かけて移動する回路にはなりません。

![更新は同一プロセスの実行順。どちらも同じエッジの処理。1 番目 → d = 1 → q に 1 を予約 → q を 1 に更新。2 番目 → e = 0 → q に 0 を予約 → q を 0 に更新。](figures/KL-RTL-025.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, d, e, output logic q);
  always_ff @(posedge clk) begin
    q <= d;
    q <= e;
  end
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-025 demo.sv
```

**3 行 5 列** に `KL-RTL-025` が 1 件（`advice`、終了値 `0`）。関連位置は後続の代入（4 行 5 列）、クロック（2 行 23 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 常に後の値を優先する | 対照例のように先の代入を省きます。最終値は同じでも、途中の更新イベントを監視する処理への影響を確認します。 |
| 条件に応じて選びたい | どの条件で `d` が勝つかを決め、`if/else` や単一の条件式にします。段送りが必要なら別のレジスタを用意します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,2 @@
   always_ff @(posedge clk) begin
-    q <= d;
     q <= e;
```

**確認方法**　`d` と `e` を互いに異なる値にして、どの条件で `d` が最終値に寄与するか説明できるか確認します。

## 検出範囲と根拠

- **検出条件**　同じクロック処理の直列なノンブロッキング代入で、一つの変数全体を再度更新する形。後の代入と前の位置を照合します。
- **対象外・限界**　分岐、部分代入、遅延を越えた追跡。他プロセスとの競合にこの実行順を当てはめることはできません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クロック | `clock` | `clk` |
| 対象レジスタ | `register` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.6、10.4.2 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-behavior) · [実装](../../../src/rtl_behavior.cpp) · [回帰試験](../../../tests/test_rtl_behavior.py)

## 関連規則

[KL-RTL-012　同じクロックエッジでの読み書き競合](KL-RTL-012.md) · [KL-RTL-026　非同期リセット分岐で可変信号を取り込む](KL-RTL-026.md)

---

[← KL-RTL-024](KL-RTL-024.md) · [索引](README.md) · [KL-RTL-026 →](KL-RTL-026.md)
