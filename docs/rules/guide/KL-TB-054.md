# KL-TB-054　括弧で囲んだ式からのメンバー選択

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#uvm-suite)　／　`tb` · `--check` · **警告**

IEEE 1800-2023 の文法では、メンバーは名前の後に選びます。括弧で囲んだ式の後に `.owner` のようなプロパティ名を続ける規則はありません。slang はこの書き方を受け付けますが、ほかのツールでは構文エラーになる場合があります。マクロの引数を括弧で保護したときに起きやすい書き方です。

![括弧で囲む → (this.r) → .owner = 1 → 文法にない書き方。名前から選ぶ → this.r → .owner = 1 → 変数の左辺。(x).get() のようなメソッド呼び出しは文法どおりです](figures/KL-TB-054.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class item;
    int owner;
  endclass
  class holder;
    item r = new();
    function void claim();
      (this.r).owner = 1;
    endfunction
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-054 --lang ja demo.sv
```

**8 行 7 列** に `KL-TB-054` が 1 件（`warning`、終了値 `1`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| オブジェクトのメンバーに代入する | `this.r.owner` のように名前から直接選びます（対照例）。 |
| 式の結果からメンバーを選ぶ | 条件演算や関数の戻り値をいったん変数に代入し、その変数から選びます。 |
| マクロの引数を保護する | 値として使う箇所だけ `(ARG)` と括弧で囲み、メンバーを選ぶ箇所は `ARG.member` と書きます。引数には名前を渡します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -5,7 +5,7 @@
   class holder;
     item r = new();
     function void claim();
-      (this.r).owner = 1;
+      this.r.owner = 1;
     endfunction
   endclass
 endmodule
```

## 検出範囲と根拠

メンバー選択の左側が、括弧で囲んだ式の場合です。クラスのプロパティと、構造体・共用体のメンバーを対象にします。代入先と `++`・`--` の対象は `write`、それ以外は `read` です。メソッド呼び出し `(x).get()` は A.8.2 の文法に合うため除きます。マクロの中の記述は、マクロを呼び出した位置に 1 回報告し、最も内側のマクロ名を `macro` に記録します。ライブラリ内の記述も対象なので、`--external-dir` で外部として区別できます。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `access` | `"write"` |
| `member` | `"owner"` |

IEEE 1800-2023 10.4.1、A.8.2、A.8.4、A.8.5 節 · [実 UVM での確認](../../EVALUATION.ja.md#uvm-suite) · [実装](../../../src/uvm_suite.cpp) · [回帰試験](../../../tests/test_uvm_suite.py)

---

[← KL-TB-053](KL-TB-053.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
