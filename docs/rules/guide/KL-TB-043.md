# KL-TB-043　オブジェクトのメンバーでは始まらない組み合わせ処理

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#issues)　／　`tb` · `--check` · **助言**

`always_comb` の暗黙の感度リストは、クラスのオブジェクトへの参照を含みません。`cfg.offset` を後から変えても処理は始まらず、`y` は `a` が変わるまで古いままです。

![メンバーを読む → offset を変更 → 処理は始まらない → y は古い値。変数に写す → offset を変更 → 変数も変わる → y が更新。処理を始めるのは、モジュールの変数や信号の変化です](figures/KL-TB-043.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input int a, output int y);
  class settings;
    int offset;
  endclass
  settings cfg = new;
  always_comb y = a + cfg.offset;
  initial #10 cfg.offset = 5;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-043 --lang ja demo.sv
```

**6 行 23 列** に `KL-TB-043` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 設定の変更をすぐに反映する | 値をモジュールの変数に写し、その変数を読みます。 |
| 変更の時点を自分で決める | `event` を用意し、`always @(a or changed)` のように明示します。 |
| 設定は時刻 0 の前に決まり、後で変わらない | このままでも結果は同じです。後から変更しないことをコメントに残します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -3,6 +3,10 @@
     int offset;
   endclass
   settings cfg = new;
-  always_comb y = a + cfg.offset;
-  initial #10 cfg.offset = 5;
+  int offset;
+  always_comb y = a + offset;
+  initial #10 begin
+    cfg.offset = 5;
+    offset = cfg.offset;
+  end
 endmodule
```

## 検出範囲と根拠

`always_comb`、`always_latch`、`always @*` が、クラスのハンドルか仮想インターフェースを通して変数を読む場合を調べます。オブジェクトの値を読むメソッドの呼び出しも含みます。定数、引数だけで決まるメソッド、同じ処理の中で代入したハンドル、`output` 引数と `ref` 引数は除きます。処理ごとに最初の 1 件を報告します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `handle` | `"class"` |
| `member` | `"offset"` |
| `process` | `"always_comb"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.2.1、25.9 節 · [検証例](../../EVALUATION.ja.md#issues) · [実装](../../../src/issues_process.cpp) · [回帰試験](../../../tests/test_issues_process.py)

---

[← KL-TB-042](KL-TB-042.md) · [索引](README.md) · [KL-TB-044 →](KL-TB-044.md)
