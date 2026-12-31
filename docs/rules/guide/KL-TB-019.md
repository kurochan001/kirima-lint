# KL-TB-019　ファイル名を受け取る引数の成否を破棄

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

`$value$plusargs` の指定が見つからなければ、出力変数は更新されません。戻り値を捨ててファイルを開くと、未設定の名前や意図しない名前を使うおそれがあります。

![成否を破棄 → 引数なし → path が未更新 → 読み出しへ進む。必須入力を確認 → 引数なし → 戻り値は 0 → 理由を示して停止。引数があることとファイルが読めることは別々に確認します](figures/KL-TB-019.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  string path;
  logic [7:0] mem[0:31];
  initial begin
    void'($value$plusargs("FILE=%s", path));
    $readmemh(path, mem);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-019 --lang ja demo.sv
```

**5 行 11 列** に `KL-TB-019` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 入力が必須 | 戻り値を検査し、指定がない場合に理由を示して停止します。 |
| 未指定を許す | 既定のファイル名を先に代入します。実際に使った名前をログに残すと再現しやすくなります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   string path;
   logic [7:0] mem[0:31];
   initial begin
-    void'($value$plusargs("FILE=%s", path));
+    if (!$value$plusargs("FILE=%s", path)) $fatal(1, "missing FILE");
     $readmemh(path, mem);
   end
 endmodule
```

## 検出範囲と根拠

直列の文で呼び出しの成否を捨て、同じ文字列や整数変数を `$readmemh`、`$readmemb` または `$fopen` の第 1 引数に使う場合です。宣言時の初期値や先行する参照がある場合と、途中で変数を別の用途に使った場合は除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `consumer` | `"$readmemh"` |
| `variable` | `"path"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 21.6、21.3、21.4 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_tb.cpp) · [回帰試験](../../../tests/test_series_tb.py)

---

[← KL-TB-018](KL-TB-018.md) · [索引](README.md) · [KL-TB-020 →](KL-TB-020.md)
