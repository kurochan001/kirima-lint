# KL-COV-003　トグル測定に含まれる測定処理

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-pitfalls)　／　`tb` · `--check` · **助言**

保存前後のトグル数を比べるとき、最初の照会結果や保存ステータスの変化が測定対象に含まれることがあります。

![自階層 → 最初の照会 → 範囲内に記録 → 再照会に影響？。子だけ → 最初の照会 → 範囲外に記録 → 子を再照会。この例では m が格納先を持つため、子 target だけを測ると記録処理が外れます。](figures/KL-COV-003.svg)

## 検出例

`demo.sv`

```systemverilog
module leaf(input bit d);
  bit copy;
  always @(d) copy = d;
endmodule
module m;
  bit d;
  leaf target(d);
  int first, last, saved;
  initial begin
    #1 d = 1;
    #1;
    first = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
    saved = $coverage_save(`SV_COV_TOGGLE, "probe_db");
    last = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
    $display("unchanged %b, status %0d", first == last, saved);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-003 --lang ja demo.sv
```

**12 行 13 列** に `KL-COV-003` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 対象回路だけを測る | 子インスタンスに範囲を絞り、記録変数を測定範囲の外に置きます。 |
| 階層全体を測る | 測定処理の変化を区別できる構成を選びます。実際のカウントは実行環境で確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -9,9 +9,9 @@
   initial begin
     #1 d = 1;
     #1;
-    first = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
+    first = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, target);
     saved = $coverage_save(`SV_COV_TOGGLE, "probe_db");
-    last = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
+    last = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, target);
     $display("unchanged %b, status %0d", first == last, saved);
   end
 endmodule
```

## 検出範囲と根拠

モジュールの initial で照会、保存、再照会を連続して別々のモジュール変数へ代入し、後で直接比較する形を扱います。同じ自階層または祖先を対象とする場合に限り、子だけの測定、未解決の名前、最大値の照会は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `after` | `"last"` |
| `before` | `"first"` |
| `saved` | `"saved"` |
| `target` | `"m"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 40.3.2.3、40.3.2.5 節 · [実装](../../../src/cov_pitfalls.cpp) · [回帰試験](../../../tests/test_cov_pitfalls.py)

---

[← KL-COV-002](KL-COV-002.md) · [索引](README.md) · [KL-COV-004 →](KL-COV-004.md)
