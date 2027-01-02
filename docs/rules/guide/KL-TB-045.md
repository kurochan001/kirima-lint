# KL-TB-045　ファイルの終わりで 1 回多く回るループ

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`$feof` が真になるのは、読み出しがファイルの終わりに達した後です。最後の行を読んだ時点ではまだ偽なので、ループはもう一度回ります。その回の `$fgets` は失敗し、`line` に正しいデータはありません。

![$feof を調べる → 最後の行を読む → まだ偽 → 1 回余分に回る。戻り値を調べる → 最後の行を読む → 次の戻り値は 0 → 行数どおり。ループの条件には、読み出し自体の結果を使います](figures/KL-TB-045.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int fd;
  string line;
  initial begin
    fd = $fopen("stimulus.txt", "r");
    while (!$feof(fd)) begin
      void'($fgets(line, fd));
      $display("%s", line);
    end
    $fclose(fd);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-045 --lang ja demo.sv
```

**7 行 13 列** に `KL-TB-045` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 行を順に処理する | `while ($fgets(line, fd) != 0)` のように、戻り値を条件にします。 |
| 書式に沿って読む | `$fscanf` の戻り値が、読みたい項目の数と等しいかを確かめます。書式を `"%h\n"` のように空白文字で終えると、最後の項目と一緒にファイルの終わりまで読み進めます。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,8 +3,7 @@
   string line;
   initial begin
     fd = $fopen("stimulus.txt", "r");
-    while (!$feof(fd)) begin
-      void'($fgets(line, fd));
+    while ($fgets(line, fd) != 0) begin
       $display("%s", line);
     end
     $fclose(fd);
```

## 検出範囲と根拠

`while` の条件が `!$feof(…)` か `$feof(…) == 0` を含み、本体の最初の `$fgets`、`$fscanf`、`$fread`、`$fgetc` の戻り値を使わずに、続きの処理へ進む場合を調べます。ファイルの内容は調べません。次のループは除きます。

- 戻り値を変数に入れ、本体かループの条件で読む
- 読んだ後に `$feof` を調べ直す
- 前に読んだデータを使ってから次を読む、または読み出しが本体の最後にある
- `$fscanf` の書式が空白文字で終わる、または文字列リテラルではない

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `read` | `"$fgets"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 21.3.4、21.3.8 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_process.cpp) · [回帰試験](../../../tests/test_issues_process.py)

---

[← KL-TB-044](KL-TB-044.md) · [索引](README.md) · [KL-TB-046 →](KL-TB-046.md)
