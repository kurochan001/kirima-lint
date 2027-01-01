# KL-TB-050　Icarus Verilog が誤計算するテストベンチの形

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

Icarus Verilog 13.0 は、一部の記述をエラーなしで受理し、規格と異なる動作をしました。キューの範囲選択では境界が無視され、キュー全体が返ります。

![範囲選択 → q は 4 要素 → head = q[0:1] → 4 要素になる。1 要素ずつ → q は 4 要素 → push_back を 2 回 → 2 要素になる。Icarus Verilog 13.0 での実行結果です。規格上は、どちらも 2 要素です](figures/KL-TB-050.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int q[$] = '{1, 2, 3, 4};
  int head[$];
  initial begin
    head = q[0:1];
    $display("%0d", head.size());
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-050 --lang ja demo.sv
```

**5 行 12 列** に `KL-TB-050` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| Icarus Verilog で実行する | 下の表の回避策に書き換えます。仮想メソッドが必要なら別のシミュレーターを使います。 |
| 別のツールだけで使う | この規則を選びません。Icarus Verilog の版を更新したら、同じ例で結果を確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -2,7 +2,7 @@
   int q[$] = '{1, 2, 3, 4};
   int head[$];
   initial begin
-    head = q[0:1];
+    for (int i = 0; i < 2; i++) head.push_back(q[i]);
     $display("%0d", head.size());
   end
 endmodule
```

## 検出範囲と根拠

実測した次の形だけを調べます。版は自動判別しません。Icarus Verilog 13.0 は UVM をコンパイルできないため、`uvm_pkg` を含む入力では指摘しません。

| `form` | 対象の形 | 観測した結果 | 回避策 |
|---|---|---|---|
| `virtualCall` | 派生クラスで上書きされた仮想メソッドを、基底クラスのハンドルか、基底クラスのメソッド内から呼ぶ | 基底クラス側を実行する | 派生クラスのハンドルで呼ぶ |
| `queueSlice` | キューの範囲選択 `q[a:b]` | キュー全体を返す | 要素を 1 件ずつコピーする |
| `queueSizeWait` | `wait (q.size() == 0)` など、要素が減ると成立する待機 | `pop_front` と `pop_back` では再開しない | 取り出した後にイベントで知らせる |
| `disableForkInTask` | 自身は `fork` を使わないタスクの中の `disable fork` | 呼び出し元が起動した処理を終了させない | 呼び出し元で `disable fork` を実行する |
| `stringLiteralOrder` | `s < "a"`、`s <= "a"` と、左右を入れ替えた `"a" > s`、`"a" >= s` | 順序に関係なく 1 を返す | リテラルを `string` 変数に入れて比べる |

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `form` | `"queueSlice"` |
| `tool` | `"Icarus Verilog"` |
| `versions` | `"13.0"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.16、7.10.1、8.20、9.4.3、9.6.3 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_tools.cpp) · [回帰試験](../../../tests/test_suite_tools.py)

---

[← KL-TB-049](KL-TB-049.md) · [索引](README.md) · [KL-TB-051 →](KL-TB-051.md)
