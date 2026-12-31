# KL-RTL-002　変数の宣言時初期化と連続代入

[全 50 規則](README.md) · [用語](README.md#glossary) · [RTL の既定検査](README.md#rtl)　／　`rtl` · 既定 · **警告**

モジュール内の静的な変数の宣言時初期化は一度だけです。`logic t = a ^ b;` は後から `a` が変化しても再計算されません。入力がまだ未確定なら、その時点の X が残ることもあります。

![初期化後に a だけが変化した場合。b は 0 に固定。変数 t → 初期化済み → a が変化 → t は以前の値。ネット t → a = 0 → t = 0 → a が 1 に変化 → t = 1 に更新。](figures/KL-RTL-002.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic a, b, output logic q);
  logic t = a ^ b;
  assign q = t;
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja demo.sv
```

**2 行 9 列** に `KL-RTL-002` が 1 件（`warning`、終了値 `1`）。関連位置は宣言（1 行 25 列）、初期化での信号参照（2 行 13 列）、宣言（1 行 28 列）、初期化での信号参照（2 行 17 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 常に XOR を出力する | 対照例のネット宣言時の代入か、変数宣言と独立した `assign t = a ^ b;` を使います。ネット宣言の `=` は連続代入です。 |
| 決めた時点の値を保存する | 入力が有効になった後の取り込み条件とクロックを記述します。電源投入時の値を要求するなら対象デバイスの初期化方針も確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic a, b, output logic q);
-  logic t = a ^ b;
+  wire t = a ^ b;
   assign q = t;
```

**確認方法**　初期化が終わった後で `b=0` を保ち、`a` だけを 0 から 1 にします。`q` も追従すべきかを仕様で確かめます。

## 検出範囲と根拠

- **検出条件**　モジュールまたは有効な generate 内の整数変数で、初期化に `static-init-value` が出て、その後の駆動元が見つからないもの。複数の参照は `references` にまとまります。
- **対象外・限界**　定数の初期値、ネット宣言、手続き内のローカル変数。別の書き手がある場合は、その更新条件を調べます。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 他の駆動元の有無 | `laterDriver` | `false` |
| 参照する信号 | `references` | `["a", "b"]` |
| 対象の変数 | `variable` | `t` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6、10.3 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-defaults) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_rtl.py)

## 関連規則

[KL-RTL-004　初期値と専用プロセスの書き込み](KL-RTL-004.md) · [KL-RTL-027　明示した感度リストの入力漏れ](KL-RTL-027.md)

---

[← KL-RTL-001](KL-RTL-001.md) · [索引](README.md) · [KL-RTL-003 →](KL-RTL-003.md)
