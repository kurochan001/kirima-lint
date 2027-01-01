# KL-RTL-003　暗黙の感度リストと代入漏れ

[規則一覧](README.md) · [用語](README.md#glossary) · [RTL の既定検査](README.md#rtl)　／　`rtl` · 既定 · **警告**

`@(*)` が決めるのは処理を起動する条件です。`en=0` で実行されても `q` には代入されず、直前の値が残ります。組み合わせ回路のつもりなら、同じ入力なのに過去の操作で出力が変わります。

![en が 0 のとき、以前の値が結果に残るかで違いが出る。else なし → en = 1, d = 1 → q = 1 → en = 0 → q = 1。else で 0 → en = 1, d = 1 → q = 1 → en = 0 → q = 0。](figures/KL-RTL-003.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic en, d, output logic q);
  always @(*) if (en) q = d;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja demo.sv
```

**2 行 23 列** に `KL-RTL-003` が 1 件（`warning`、終了値 `1`）。関連位置は宣言（1 行 45 列）、組み合わせ回路のプロセス（2 行 3 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 無効時は 0 | 対照例のように `else` を加えます。分岐が多い場合は先頭の既定代入と、条件成立時の上書きに分けると抜けを追えます。 |
| 保持が必要 | レベルで透過するラッチとエッジで動く FF を区別します。意図したラッチなら `always_latch` で表し、透過する期間を確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic en, d, output logic q);
-  always @(*) if (en) q = d;
+  always @(*) if (en) q = d; else q = 1'b0;
 endmodule
```

**確認方法**　`en=1, d=1` で 1 を通した後に `en=0` とし、`d` を 0 にします。期待する `q` が 1 か 0 かで分岐の仕様を決めます。

## 検出範囲と根拠

- **検出条件**　`always @*` または `always @(*)` のデータフローで、変数への代入が一部の経路に欠ける場合。`variable` が保持され得る対象です。
- **対象外・限界**　明示的なクロック、先頭で既定値を代入した完全な経路、`always_latch`。範囲が定数の `for` は、添字を `integer i;` のように外で宣言していても繰り返しを展開して判定します。添字を本体で変更するループ、途中で抜けるループ、範囲が変数のループは、本体を実行しない経路があるものとして扱います。添字自体は、設計全体で、最初に値を設定する `for` の中でしか使わない場合に限り対象外です。ループの後や別の回路で読む添字と、出力ポートの添字は指摘します。`always_comb` のラッチ診断は slang 側でも確認します。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| プロセスの種類 | `process` | `always @*` |
| 対象の変数 | `variable` | `q` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2、9.4.2、12.4 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-defaults) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_rtl.py)

## 関連規則

[KL-RTL-005　組み合わせ処理で自分の更新前の値を読む](KL-RTL-005.md) · [KL-RTL-014　条件付き代入を飛ばした経路での読み出し](KL-RTL-014.md) · [KL-RTL-027　明示した感度リストの入力漏れ](KL-RTL-027.md)

---

[← KL-RTL-002](KL-RTL-002.md) · [索引](README.md) · [KL-RTL-004 →](KL-RTL-004.md)
