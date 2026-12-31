# KL-UVM-002　compare の不一致を合否に反映しない

[全 50 規則](README.md) · [用語](README.md#glossary) · [UVM](README.md#uvm)　／　`tb` · `--check` · **助言／警告**

`a.compare(b)` の結果を捨てると、呼び出し側は一致と不一致を同じ経路で処理します。比較内部に報告処理があっても、それがテスト全体の失敗条件に含まれるかは別の確認点です。例は不一致を表す 0 を返します。

![不一致時の経路。呼び出し側がテストの合否を決める場合。比較のみ → a.compare(b) → 戻り値 0 を破棄 → 分岐なし。結果を利用 → a.compare(b) → 不一致を認識 → 失敗に反映。](figures/KL-UVM-002.svg)

## 検出例

例の `uvm_pkg` は呼び出し先を区別するための模擬宣言です。実際の UVM と一緒にコンパイルせず、単独で検査します。メソッド本体は UVM の動作を再現していません。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_object;
    function bit compare(uvm_object other, int options = 0);
      return 0;
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  uvm_object a = new, b = new;
  initial void'(a.compare(b));
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-UVM-002 demo.sv
```

**11 行 17 列** に `KL-UVM-002` が 1 件（`advice`、終了値 `0`）。関連位置は解決先のメソッド（3 行 18 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 呼び出し側が判定する | 対照例は不一致で停止します。複数件を集計するなら、失敗数と期待値・実測値の識別子を保存し最終判定に接続します。 |
| 比較側で既に報告する | 報告の重大度や抑制設定を含めて、確実に不合格になる経路を確認します。同じ不一致を二重に数えないよう責任を一か所に置きます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -10,3 +10,3 @@
   uvm_object a = new, b = new;
-  initial void'(a.compare(b));
+  initial if (!a.compare(b)) $fatal(1);
 endmodule
```

**確認方法**　一項目だけ異なるオブジェクトを用意し、最終的な失敗数が 1 増える経路を確認します。

## 検出範囲と根拠

- **検出条件**　`uvm_pkg::uvm_object` の対象メソッドとその継承呼び出しで戻り値を捨てる場合。`use` が `unused` なら元の警告と統合し、`void-cast` なら助言です。
- **対象外・限界**　戻り値を保存、分岐、関数の引数に使う形。実行時の比較対象や独自の集計方法は追跡しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クラス | `class` | `uvm_object` |
| メソッド | `method` | `compare` |
| パッケージ | `package` | `uvm_pkg` |
| 戻り値の扱い | `use` | `void-cast` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm)　`uvm_object::compare`

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8、13 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#uvm) · [実装](../../../src/uvm.cpp) · [回帰試験](../../../tests/test_uvm.py)

## 関連規則

[KL-UVM-001　設定取得 get の成否を破棄](KL-UVM-001.md) · [KL-TB-001　未知値で不一致を見逃す比較](KL-TB-001.md)

---

[← KL-UVM-001](KL-UVM-001.md) · [索引](README.md) · [KL-UVM-003 →](KL-UVM-003.md)
