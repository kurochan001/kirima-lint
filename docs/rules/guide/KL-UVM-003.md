# KL-UVM-003　objection を残す早期 return

[全 50 規則](README.md) · [用語](README.md#glossary) · [UVM](README.md#uvm)　／　`tb` · `--check`（実験） · **助言**

`raise_objection(this)` はフェーズを継続する要求です。`stop_now` が真の経路では `return` が `drop_objection(this)` を飛び越えます。他の処理が引き取らなければ要求が残り、フェーズの終了を妨げる可能性があります。

![この処理が増やした objection を数える。途中で戻ると 1 件残る。中断 → raise で +1 → return → 差し引き +1。通常 → raise で +1 → drop で −1 → 差し引き 0。](figures/KL-UVM-003.svg)

## 検出例

例の `uvm_pkg` は呼び出し先を区別するための模擬宣言です。実際の UVM と一緒にコンパイルせず、単独で検査します。メソッド本体は UVM の動作を再現していません。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_object;
  endclass
  class uvm_phase;
    function void raise_objection(uvm_object obj, string desc="", int count=1);
    endfunction
    function void drop_objection(uvm_object obj, string desc="", int count=1);
    endfunction
  endclass
  class uvm_component extends uvm_object;
    virtual task run_phase(uvm_phase phase);
    endtask
  endclass
endpackage
module test;
  import uvm_pkg::*;
  class driver extends uvm_component;
    bit stop_now;
    virtual task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      if (stop_now) return;
      phase.drop_objection(this);
    endtask
  endclass
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-UVM-003 demo.sv
```

**21 行 21 列** に `KL-UVM-003` が 1 件（`advice`、終了値 `0`）。関連位置はobjection の開始（20 行 7 列）、戻り条件（21 行 11 列）、飛ばす解放処理（22 行 7 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 開始前に中断できる | 条件を raise より前に判定します。中断経路では raise も drop も実行しないので、この処理による増減は 0 です。 |
| 開始後に中断する | 対照例のように処理本体だけを条件で囲み、最後に共通の drop を通します。二重解放を避けるため、別の終了経路も確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -20,3 +20,3 @@
       phase.raise_objection(this);
-      if (stop_now) return;
+      if (!stop_now) $display("work");
       phase.drop_objection(this);
```

**確認方法**　通常終了と中断で、このオブジェクトが同じ phase に対して増減させた回数の差がどちらも 0 かを数えます。

## 検出範囲と根拠

- **検出条件**　`uvm_component` 派生クラスの `run_phase` にある raise、1 ビットのメンバーを条件とする直接の return、drop の 3 文。同じ phase 仮引数、`this`、既定の説明と回数 1 に限ります。
- **対象外・限界**　ラッパー、入れ子、並列処理、別の phase やオブジェクト、他のメソッドでの解放。実際の停止や条件の到達性は断定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クラス | `class` | `driver` |
| 条件 | `condition` | `stop_now` |
| 対象のオブジェクト | `object` | `this` |
| パッケージ | `package` | `uvm_pkg` |
| フェーズ引数 | `phase` | `phase` |
| タスク | `task` | `run_phase` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm)　`uvm_phase::raise_objection / drop_objection`

この規則は実験中です。単純な記述に範囲を絞っており、対象外の経路は個別に確認してください。

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8、13 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#experiments) · [実装](../../../src/uvm.cpp) · [回帰試験](../../../tests/test_objection.py)

## 関連規則

[KL-UVM-001　設定取得 get の成否を破棄](KL-UVM-001.md) · [KL-UVM-002　compare の不一致を合否に反映しない](KL-UVM-002.md)

---

[← KL-UVM-002](KL-UVM-002.md) · [索引](README.md) · [KL-SVA-001 →](KL-SVA-001.md)
