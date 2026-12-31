# KL-TB-020　エラー報告直後の正常終了扱い

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

`$error` の直後に `$finish` すると、実行ツールや設定によってはエラー行が出ても終了値が 0 になります。終了値だけで判定する回帰テストでは誤って合格にするおそれがあります。

![終了値のみ → $error → $finish → 0 なら合格扱い。報告も集計 → $error → エラーを記録 → 回帰は不合格。実行の終了とテストの合否を分けて確認します](figures/KL-TB-020.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic failed);
  initial begin
    if (failed) begin
      $error("check failed");
      $finish;
    end
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-020 --lang ja demo.sv
```

**5 行 7 列** に `KL-TB-020` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 即座に異常終了する | `$fatal` と、使用中の実行器の終了値を確認します。以降の検査は打ち切られます。 |
| ほかの検査を続ける | エラーを集計し、最終判定やログ照合で失敗を反映します。すでに照合している場合は変更不要です。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -1,8 +1,7 @@
 module demo(input logic failed);
   initial begin
     if (failed) begin
-      $error("check failed");
-      $finish;
+      $fatal(1, "check failed");
     end
   end
 endmodule
```

## 検出範囲と根拠

同じ直列ブロックに直接並ぶ 2 文を調べます。別の分岐や `fork` の並列な文、独自の報告タスクやランナーの設定は調べません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `report` | `"$error"` |
| `termination` | `"$finish"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 20.2、20.10 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_tb.cpp) · [回帰試験](../../../tests/test_series_tb.py)

---

[← KL-TB-019](KL-TB-019.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
