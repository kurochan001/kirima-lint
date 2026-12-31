# KL-COV-009　浅いコピー直後に埋め込み covergroup を使用

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#series-verification)　／　`tb` · `--check` · **助言**

`b = new a;` でクラスを浅くコピーすると、コピー先の埋め込み covergroup のハンドルは null になります。元のオブジェクトで測定を開始していても、コピー先から直接 `sample()` を呼べません。

![浅いコピー → b = new a → b.cg は null → sample 不可。新規に生成 → b = new → cg を生成 → sample 可能。コンストラクタが埋め込みグループを生成する例です](figures/KL-COV-009.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class monitor;
    int data;
    covergroup cg;
      cp: coverpoint data;
    endgroup
    function new();
      cg = new;
    endfunction
  endclass
  monitor a, b;
  initial begin
    a = new;
    b = new a;
    b.cg.sample();
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-COV-009 --lang ja demo.sv
```

**15 行 5 列** に `KL-COV-009` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 個別にカバレッジを取る | コンストラクタでグループを生成します。対照例ではほかのデータも新規に初期化されるため、必要な値は別途移します。 |
| データだけをコピーする | グループが null の場合は測定しないようにします。測定対象が減るため母数も確認します。 |

**対照例**　次の差分を適用し、同じコマンドを実行すると指摘は 0 件です。

```diff
@@ -11,7 +11,7 @@
   monitor a, b;
   initial begin
     a = new;
-    b = new a;
+    b = new;
     b.cg.sample();
   end
 endmodule
```

## 検出範囲と根拠

コピー先の変数から直後にインスタンス操作を呼ぶ場合に限ります。通常の covergroup 型のプロパティ、型全体の `get_coverage()`、ガード付きの呼び出しは除外します。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `covergroup` | `"cg"` |
| `method` | `"sample"` |
| `object` | `"b"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8.12、19.3 節 · [検証例](../../EVALUATION.ja.md#series-verification) · [実装](../../../src/series_cov.cpp) · [回帰試験](../../../tests/test_series_cov.py)

---

[← KL-COV-008](KL-COV-008.md) · [索引](README.md) · [KL-COV-010 →](KL-COV-010.md)
