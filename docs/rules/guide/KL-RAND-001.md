# KL-RAND-001　即時アサーションの中で刺激を生成

[全 50 規則](README.md) · [用語](README.md#glossary) · [乱数生成と制約](README.md#rand)　／　`tb` · 既定 · **警告**

`randomize()` は値を生成する処理と、成功を表す戻り値を併せ持ちます。`assert (tr.randomize())` では即時アサーションの条件評価が省かれると、生成自体も実行されず、古い値のまま試験が進むおそれがあります。

![条件の評価を省く設定を想定。生成を通常の制御文に置くと切り離せる。条件内の生成 → assert → 条件評価を省略 → 生成なし。独立した生成 → randomize() → 成功を検査 → 成功なら送信可能。](figures/KL-RAND-001.svg)

## 検出例

`demo.sv`

```systemverilog
module stimulus;
  class item;
    rand bit [7:0] data;
  endclass
  initial begin
    automatic item tr = new();
    assert (tr.randomize());
  end
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja demo.sv
```

**7 行 13 列** に `KL-RAND-001` が 1 件（`warning`、終了値 `1`）。関連位置は即時アサーション（7 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 生成できなければ停止する | 対照例は通常の制御文で生成と失敗処理を行います。失敗後の値を有効なトランザクションとして送らないようにします。 |
| 再試行する設計 | 生成結果を変数に保存し、最大試行回数と断念時の処理を決めます。矛盾した制約で無限に再試行しないようにします。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -6,3 +6,3 @@
     automatic item tr = new();
-    assert (tr.randomize());
+    if (!tr.randomize()) $fatal(1, "randomize failed");
   end
```

**確認方法**　アサーションの有効・無効にかかわらず、意図した生成回数と送信回数が保たれるかを確認します。

## 検出範囲と根拠

- **検出条件**　即時 assert の条件内にある組み込みの `randomize()` 呼び出し。`condition` と `call` で位置づけを確認します。
- **対象外・限界**　結果を先に保存してから検査する形、アクション部だけの呼び出し。戻り値の単純な未使用は別の診断です。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 呼び出し | `call` | `randomize` |
| 条件 | `condition` | `immediate-assert` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 16、18 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#kl-rand-001) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_tb.py)

## 関連規則

[KL-RAND-002　インライン制約で隠れた同名の変数](KL-RAND-002.md) · [KL-SVA-001　$past が必要とする履歴の不足](KL-SVA-001.md)

---

[← KL-TB-009](KL-TB-009.md) · [索引](README.md) · [KL-RAND-002 →](KL-RAND-002.md)
