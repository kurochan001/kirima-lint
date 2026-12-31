# KL-UVM-001　設定取得 get の成否を破棄

[全 50 規則](README.md) · [用語](README.md#glossary) · [UVM](README.md#uvm)　／　`tb` · `--check` · **助言／警告**

`uvm_config_db#(T)::get` の成否を捨てると、値が見つからなかった場合と、たまたま初期値と同じ設定が得られた場合を区別できません。例では戻り値を 0 に固定し、失敗を受け取る場所に注目します。

![失敗時の戻り値は 0。必須設定なら、使用を開始する前に止める。戻り値を破棄 → get が失敗 → void キャスト → 失敗を見逃す。結果で分岐 → get が失敗 → 戻り値が 0 → 失敗を報告。](figures/KL-UVM-001.svg)

## 検出例

例の `uvm_pkg` は呼び出し先を区別するための模擬宣言です。実際の UVM と一緒にコンパイルせず、単独で検査します。メソッド本体は UVM の動作を再現していません。

`demo.sv`

```systemverilog
package uvm_pkg;
  class uvm_config_db #(type T = bit);
    static function bit get(int id, string path, string key, inout T result);
      return 0;
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  int val;
  initial void'(uvm_config_db#(int)::get(1, "", "option", val));
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-UVM-001 demo.sv
```

**11 行 17 列** に `KL-UVM-001` が 1 件（`advice`、終了値 `0`）。関連位置は解決先のメソッド（3 行 25 列）、設定の取得先（11 行 59 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 必須の設定 | 対照例は失敗時に停止します。実際の環境では検索の起点、インスタンス経路、キー、型を特定できる情報を残します。 |
| 任意の設定 | 失敗した場合だけ既定値を明示し、採用した値と出所を記録します。ハンドルなら成功時にも null を許すかを確認します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -10,3 +10,3 @@
   int val;
-  initial void'(uvm_config_db#(int)::get(1, "", "option", val));
+  initial if (!uvm_config_db#(int)::get(1, "", "option", val)) $fatal(1);
 endmodule
```

**確認方法**　未設定、既定値と同じ値を設定、異なる値を設定、の 3 ケースで初期化の経路を追います。

## 検出範囲と根拠

- **検出条件**　`uvm_pkg` のクラス、メソッド、引数と 1 ビットの戻り値を照合します。裸の呼び出しは `unused-result` と合わせた警告、`void'` による破棄は助言です。
- **対象外・限界**　結果の代入、分岐、他の関数への受け渡し、異なるパッケージやシグネチャ。取得先の存在や値の妥当性は調べません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| クラス | `class` | `uvm_config_db` |
| メソッド | `method` | `get` |
| パッケージ | `package` | `uvm_pkg` |
| 戻り値の扱い | `use` | `void-cast` |

[Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm)　`uvm_config_db::get`

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8、13 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#uvm) · [実装](../../../src/uvm.cpp) · [回帰試験](../../../tests/test_uvm.py)

## 関連規則

[KL-UVM-002　compare の不一致を合否に反映しない](KL-UVM-002.md) · [KL-TB-006　未代入のクラスハンドルを参照](KL-TB-006.md)

---

[← KL-RAND-002](KL-RAND-002.md) · [索引](README.md) · [KL-UVM-002 →](KL-UVM-002.md)
