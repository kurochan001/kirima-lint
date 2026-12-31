# KL-TB-009　階層を越える force

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--check` · **助言**

`force dut.a = 1` は階層名を解決した対象へ強制値を与えます。例の対象は `top.dut.a` です。単発の代入とは違い、解除するまで通常の駆動を上書きし続けるため、後の試験まで影響が残り得ます。

![この例で force が作用する先。解除後の更新条件も対象ごとに確認。階層越し → top → dut に移動 → top.dut.a。ローカル → top → 同じスコープ → top.probe。](figures/KL-TB-009.svg)

## 検出例

`demo.sv`

```systemverilog
module device;
  logic a;
endmodule
module top;
  device dut();
  initial force dut.a = 1;
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-TB-009 demo.sv
```

**6 行 17 列** に `KL-TB-009` が 1 件（`advice`、終了値 `0`）。関連位置は対象の宣言（2 行 9 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 故障注入として必要 | 解決先、開始条件、`release` の実行経路を対応させます。解除後にいつ通常値へ戻るかはネットと変数、次の駆動によって異なります。 |
| 手元の観測用信号を操作する | 対照例はローカル変数に対象を変え、境界だけを比較します。DUT には注入されません。階層名の先頭を機械的に削ると別対象を指すおそれがあります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -5,3 +5,4 @@
   device dut();
-  initial force dut.a = 1;
+  logic probe;
+  initial force probe = 1;
 endmodule
```

**確認方法**　インスタンスが複数ある構成で対象が一意か、失敗終了やタイムアウトの経路でも強制値が残らないか確認します。

## 検出範囲と根拠

- **検出条件**　モジュール境界を越えた単純な階層名への `force`。`resolvedTarget` が解決先、`modulePrefix` は先頭が所属モジュール名と一致したかを表します。
- **対象外・限界**　ローカルな対象、単なる階層代入。接頭辞の要否や解除経路の完全性は判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 所属モジュール | `module` | `top` |
| 所属モジュール名で始まるか | `modulePrefix` | `false` |
| 解決した対象 | `resolvedTarget` | `top.dut.a` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 10.6、23 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#tb-options) · [実装](../../../src/tb_optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-TB-008　ファイル順による時間単位・精度の変化](KL-TB-008.md) · [KL-RTL-007　入力ポートのネットと変数](KL-RTL-007.md)

---

[← KL-TB-008](KL-TB-008.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
