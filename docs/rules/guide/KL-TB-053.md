# KL-TB-053　捨てられた $cast の失敗

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#suite-findings)　／　`tb` · `--check` · **助言**

関数として呼んだ `$cast` は、失敗しても 0 を返すだけで、メッセージを出しません。`void'(…)` で戻り値を捨てると、代入先に残った前の値をそのまま使い続けます。

![戻り値を捨てる → p は Write → 変換に失敗 → 前の addr を表示。戻り値を調べる → p は Write → 0 を検出 → $fatal で報告。失敗しても r は変わらないため、前に受け取ったオブジェクトを読みます](figures/KL-TB-053.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class Packet; endclass
  class Read extends Packet; int addr = 7; endclass
  class Write extends Packet; endclass
  initial begin
    automatic Read r = new;
    automatic Write w = new;
    automatic Packet p = w;
    void'($cast(r, p));
    $display("%0d", r.addr);
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-053 --lang ja demo.sv
```

**9 行 11 列** に `KL-TB-053` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 必ず変換できるはず | `if (!$cast(…))` で失敗を報告するか、`$cast(r, p);` とタスクで呼び、実行時エラーにします。 |
| 変換できるときだけ使う | `if ($cast(r, p))` の中で使います。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -6,7 +6,7 @@
     automatic Read r = new;
     automatic Write w = new;
     automatic Packet p = w;
-    void'($cast(r, p));
+    if (!$cast(r, p)) $fatal(1, "not a Read");
     $display("%0d", r.addr);
   end
 endmodule
```

## 検出範囲と根拠

`void'($cast(代入先, 元))` を調べます。同じ処理の中で代入先を `null` と比べる場合と、代入先を `if` の条件に使う場合は、失敗を調べているとみなして除きます。変換が必ず成功するかは判定しません。

元の事例は kirimasim-tests の [#47](https://github.com/kurochan001/kirimasim-tests/issues/47) です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `destination` | `"r"` |
| `kind` | `"class"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6.24.2、8.16 節 · [検証例](../../EVALUATION.ja.md#suite-findings) · [実装](../../../src/suite_run.cpp) · [回帰試験](../../../tests/test_suite_run.py)

---

[← KL-TB-052](KL-TB-052.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
