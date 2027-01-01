# KL-TB-052　program の終了と同時に消える join_none

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

`program` は、すべての `initial` が最後まで進むと終わり、そこから起動した処理も終わらせます。最後の文が `fork … join_none` だと、起動した処理は結果を出す前に消えます。

![待たない → 処理を起動 → program が終了 → done は出ない。wait fork → 処理を起動 → 完了を待つ → done を表示。規格の動作です。起動した処理を続けるツールもあり、結果が一致しません](figures/KL-TB-052.svg)

## 検出例

`demo.sv`

```systemverilog
program demo;
  initial begin
    fork
      #10 $display("done");
    join_none
  end
endprogram
```

```sh
build/kirima-lint --profile tb --check KL-TB-052 --lang ja demo.sv
```

**3 行 5 列** に `KL-TB-052` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 処理の完了まで待つ | `wait fork` を加えるか、`join` に変えます。 |
| 一定時間だけ動かす | 遅延やクロックを待ってから `initial` を終えます。 |
| 終了で止めてよい監視処理 | 意図を注記し、[期限付きの除外](../../POLICY.ja.md)に登録します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,5 +3,6 @@
     fork
       #10 $display("done");
     join_none
+    wait fork;
   end
 endprogram
```

## 検出範囲と根拠

`program` にただ一つある `initial` で、`fork … join_none` の後に時間を進める文がない場合を調べます。`initial` が複数ある `program` では、ほかの処理が終了を遅らせるため判定しません。`module` の中の同じ記述は、親が終わっても処理が続くので対象外です。

掲載例では、Icarus Verilog 13.0 と Verilator 5.054 は `done` を表示し、kirimasim 0.7.5 は表示せずに終わりました。表示に頼る試験は、規格どおりのツールに移すと検査が抜けます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `join` | `"join_none"` |
| `program` | `"demo"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 24.3 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_run.cpp) · [回帰試験](../../../tests/test_suite_run.py)

---

[← KL-TB-051](KL-TB-051.md) · [索引](README.md) · [KL-TB-053 →](KL-TB-053.md)
