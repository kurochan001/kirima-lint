# KL-TB-006　未代入のクラスハンドルを参照

[規則一覧](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--check` · **助言**

`item h;` は参照を置く場所を宣言します。インスタンスの生成は別の操作です。代入されていない `h` は null なので、`h.v` は読み出す対象がありません。`v` の初期値が 0 でも解決しません。

![ハンドルの宣言と、参照先の生成は別の操作。宣言だけ → item h → h は null → h.v の参照先なし。生成あり → item h = new → 実体を参照 → h.v を読める。](figures/KL-TB-006.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class item;
    int v;
  endclass
  initial begin
    automatic item h;
    $display(h.v);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-TB-006 demo.sv
```

**7 行 14 列** に `KL-TB-006` が 1 件（`advice`、終了値 `0`）。関連位置はハンドルの宣言（6 行 20 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| この処理が所有する | 対照例の `new` で生成してから読みます。コンストラクタ引数と、読み出すデータを誰が初期化するかも決めます。 |
| 外部が所有する | 受け渡しの成功と `h != null` を参照前に検査します。新しい空オブジェクトを作ると、本来届くべきデータの欠落が隠れます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -5,3 +5,3 @@
   initial begin
-    automatic item h;
+    automatic item h = new;
     $display(h.v);
```

**確認方法**　正常な受け渡し、取得失敗、意図した欠席の各経路で、参照を続行してよいかを確認します。

## 検出範囲と根拠

- **検出条件**　未初期化のローカル自動変数に対して追加解析の `unassigned-variable` がある場合に、メンバーやメソッドの参照を示します。
- **対象外・限界**　外から代入可能なモジュール変数、参照していない変数、オブジェクトを必要としない static メンバーやパラメータの参照。代入済みでも null が渡される可能性までは判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 根拠となる診断 | `diagnostic` | `unassigned-variable` |
| ハンドル | `handle` | `h` |
| 宣言型 | `type` | `demo.item` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#tb-options) · [実装](../../../src/tb_optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-TB-005　基底型から呼ぶ非 virtual メソッド](KL-TB-005.md) · [KL-UVM-001　設定取得 get の成否を破棄](KL-UVM-001.md)

---

[← KL-TB-005](KL-TB-005.md) · [索引](README.md) · [KL-TB-007 →](KL-TB-007.md)
