# KL-TB-017　リテラルだけで決まる検査結果

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#ddr)　／　`tb` · `--check` · **助言**

`enabled` が 1 でも、`&& 1'b0` があるとエラー処理には進みません。逆に論理和に真を含めると、合否関数が常に成功する場合があります。

![偽との論理積 → enabled = 1 → 1 && 0 → 検査しない。入力だけで判断 → enabled = 1 → 条件は真 → エラーを報告。テストが通ったときは、検査本体に到達したかも確認します。](figures/KL-TB-017.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic enabled);
  initial if (enabled && 1'b0) $error("lost");
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-017 --lang ja demo.sv
```

**2 行 26 列** に `KL-TB-017` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 入力に応じて検査する | 対照例のように無効化した項を外し、検査が実際に失敗する負例を用意します。 |
| 一時的に検査を止める | 設定値で切り替え、停止している検査と再有効化の条件をログに残します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo(input logic enabled);
-  initial if (enabled && 1'b0) $error("lost");
+  initial if (enabled) $error("lost");
 endmodule
```

## 検出範囲と根拠

`if` の偽の整数リテラル、または `if` や `return` の論理積全体を偽、論理和全体を真に固定する整数リテラルを調べます。パラメータや X/Z を含むリテラル、単なる定数の返却は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `context` | `"if"` |
| `operator` | `"&&"` |
| `result` | `false` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 11.4 節 · [評価結果](../../EVALUATION.ja.md#ddr) · [実装](../../../src/ddr_decision.cpp) · [回帰試験](../../../tests/test_ddr_decision.py)

---

[← KL-TB-016](KL-TB-016.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
