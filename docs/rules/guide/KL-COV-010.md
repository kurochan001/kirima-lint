# KL-COV-010　ビン定義の定数を生成後に初期化

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

埋め込み covergroup のビンがインスタンス定数を使う場合、生成時点で値が必要です。後で `limit = 7;` を実行しても、すでに生成したビンの定義には反映されません。

![順序が逆 → cg を生成 → limit に代入 → ビン定義に間に合わない。正しい順序 → limit に代入 → cg を生成 → ビン定義に 7 を使用。ビンが値を必要とする時点は最初のサンプルより前です](figures/KL-COV-010.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class monitor;
    const int limit;
    int data;
    covergroup cg;
      cp: coverpoint data { bins upper = {limit}; }
    endgroup
    function new();
      cg = new;
      limit = 7;
    endfunction
  endclass
  monitor a;
  initial a = new;
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-010 --lang ja demo.sv
```

**10 行 7 列** に `KL-COV-010` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| インスタンスごとの上限を使う | コンストラクタで上限を先に設定してからグループを生成します。 |
| クラス全体で同じ上限を使う | 宣言時に確定する定数を使います。インスタンスごとの変更はできなくなります。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -6,8 +6,8 @@
       cp: coverpoint data { bins upper = {limit}; }
     endgroup
     function new();
+      limit = 7;
       cg = new;
-      limit = 7;
     endfunction
   endclass
   monitor a;
```

## 検出範囲と根拠

同じ直列ブロック内でグループの生成後にクラスのインスタンス定数へ代入し、ビンの値や個数などがその定数を参照する場合です。サンプル時の式や `iff` だけからの参照は除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `bin` | `"upper"` |
| `constant` | `"limit"` |
| `covergroup` | `"cg"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 19.5 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_cov.cpp) · [回帰試験](../../../tests/test_series_cov.py)

---

[← KL-COV-009](KL-COV-009.md) · [索引](README.md) · [KL-AMS-001 →](KL-AMS-001.md)
