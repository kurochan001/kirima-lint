# KL-TB-044　ほかの呼び出しも終わらせる disable

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`disable` は名前を指定した文なので、同じブロックを実行しているすべての呼び出しを終わらせます。一つのオブジェクトが `disable work;` を実行すると、別のオブジェクトの `work` も途中で止まります。

![disable work → a の条件が成立 → work をすべて停止 → b も途中で終了。break → a の条件が成立 → a のループを抜ける → b は最後まで。自分のループだけを抜けるには、break か return を使います](figures/KL-TB-044.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class agent;
    string name;
    function new(string name);
      this.name = name;
    endfunction
    task run(int limit);
      begin : work
        for (int i = 0; ; i++) begin
          #10;
          if (i == limit) disable work;
        end
      end
      $display("%0t %s done", $time, name);
    endtask
  endclass
  agent a = new("a"), b = new("b");
  initial fork
    a.run(1);
    b.run(3);
  join
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-044 --lang ja demo.sv
```

**11 行 27 列** に `KL-TB-044` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| この呼び出しだけを終える | `return`、`break`、`continue` を使います。 |
| この呼び出しが起動した子プロセスを止める | `fork…join` で囲んだ中で `disable fork` を使うか、`process` の `kill()` を使います。 |
| すべての呼び出しをまとめて止める | `disable` は目的に合います。その旨をコメントに残します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -8,7 +8,7 @@
       begin : work
         for (int i = 0; ; i++) begin
           #10;
-          if (i == limit) disable work;
+          if (i == limit) break;
         end
       end
       $display("%0t %s done", $time, name);
```

## 検出範囲と根拠

同時に実行されうるタスクが、自分自身か自分の中の名前付きブロックを無効にする場合を調べます。クラスのタスクは、オブジェクトの数を決められないため対象です。モジュールやパッケージのタスクは、並行して動く二つ以上の呼び出しが見つかる場合だけ報告します。途中で待たないブロックと、`uvm_test` から派生したクラスは除きます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `inside` | `true` |
| `kind` | `"block"` |
| `target` | `"work"` |
| `task` | `"run"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.6.2 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_task.cpp) · [回帰試験](../../../tests/test_issues_task.py)

---

[← KL-TB-043](KL-TB-043.md) · [索引](README.md) · [KL-TB-045 →](KL-TB-045.md)
