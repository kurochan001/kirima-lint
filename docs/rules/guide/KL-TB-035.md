# KL-TB-035　書き込んだ直後に読む連続代入の結果

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#semantics)　／　`tb` · `--check` · **助言**

連続代入は `initial` とは別のプロセスです。`a` に書き込んだ次の文で `y` を読んでも、更新が終わっている保証はありません。正しい回路でも、実行順によって比較が失敗します。

![すぐに比較 → a = 3 → y を読む → y は不定か 4。待って比較 → a = 3 → #1 だけ待つ → y = 4。同じ時刻の中で、どちらのプロセスが先に進むかは決まっていません](figures/KL-TB-035.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  logic [7:0] a, y;
  assign y = a + 8'd1;
  initial begin
    a = 8'd3;
    if (y !== 8'd4) $error("y = %0d", y);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-035 --lang ja demo.sv
```

**6 行 9 列** に `KL-TB-035` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 組み合わせ回路の結果を調べる | 時間を進めるか、次のクロックエッジまで待ってから比較します。 |
| 書き込む前の値を残す | 書き込みより前に別の変数へ保存します。実行順に左右されません。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,6 +3,7 @@
   assign y = a + 8'd1;
   initial begin
     a = 8'd3;
+    #1;
     if (y !== 8'd4) $error("y = %0d", y);
   end
 endmodule
```

## 検出範囲と根拠

同じモジュールの `initial` とタスクで、変数への `=` の後、時間を進めずに連続代入の結果を読む箇所を調べます。複数の連続代入を経由する場合も追います。遅延付きの連続代入、`<=` による書き込み、`$strobe`、`$monitor`、遅延付きの即時アサーション、`force` と `release` は除きます。指摘は出力ごとに、次の書き込みまで 1 件です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `input` | `"a"` |
| `output` | `"y"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.7、4.9.1 節 · [検証例](../../EVALUATION.ja.md#semantics) · [実装](../../../src/semantics_static.cpp) · [回帰試験](../../../tests/test_semantics_static.py)

---

[← KL-TB-034](KL-TB-034.md) · [索引](README.md) · [KL-TB-036 →](KL-TB-036.md)
