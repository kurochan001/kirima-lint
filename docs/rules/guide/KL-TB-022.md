# KL-TB-022　ファイルを開いた結果の未確認

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#verification)　／　`tb` · `--check` · **助言**

`$fopen` は失敗すると 0 を返します。ファイル名を指定できても、権限や出力先の問題でファイルを作成できないことがあります。

![未確認 → 開くのに失敗 → fd = 0 → 出力を試みる。確認あり → 開くのに失敗 → fd = 0 → 理由を報告。ファイル名を取得できたこととファイルを開けたことを別々に確認します。](figures/KL-TB-022.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int fd;
  initial begin
    fd = $fopen("run.log", "w");
    $fdisplay(fd, "ready");
    $fclose(fd);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-022 --lang ja demo.sv
```

**4 行 10 列** に `KL-TB-022` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 結果の保存が必須 | 戻り値が 0 なら入力や期待値の処理を始めず、失敗を報告します。 |
| 任意のログ出力 | 有効な記述子を得たときだけファイルへ出力し、必要なら別の出力先を使います。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,6 +2,7 @@
   int fd;
   initial begin
     fd = $fopen("run.log", "w");
+    if (fd == 0) $fatal(1, "Cannot open run.log");
     $fdisplay(fd, "ready");
     $fclose(fd);
   end
```

## 検出範囲と根拠

同じ直列処理で開いた記述子の最初の入出力と、コンストラクタで開いたフィールドの同一クラス内での直接使用を調べます。途中に別の参照、再代入、分岐やユーザー定義の手続き呼び出しがあると追跡を止めます。複数のメソッドで使用しても、同じ `$fopen` には 1 件だけ報告します。メソッドの実行順は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `consumer` | `"$fdisplay"` |
| `variable` | `"fd"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 21.3.1、21.3.2 節 · [検証例](../../EVALUATION.ja.md#verification) · [実装](../../../src/verify_files.cpp) · [回帰試験](../../../tests/test_verify_tb.py)

---

[← KL-TB-021](KL-TB-021.md) · [索引](README.md) · [KL-TB-023 →](KL-TB-023.md)
