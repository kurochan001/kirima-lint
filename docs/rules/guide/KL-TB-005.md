# KL-TB-005　基底型から呼ぶ非 virtual メソッド

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--check` · **助言**

`obj` と `p` は同じ派生オブジェクトを指します。ところが基底クラスの `value` は非 virtual です。`p.value()` ではハンドルの宣言型 `base` の関数を呼び、例では 1 が返ります。派生側に同名の関数を書くだけでは切り替わりません。

![同じ p.value() でも、呼び出す関数を選ぶ根拠が異なる。非 virtual → p の宣言型 → base.value() → 戻り値 1。virtual → p の参照先 → derived.value() → 戻り値 2。](figures/KL-TB-005.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  class base;
    function int value(); return 1; endfunction
  endclass
  class derived extends base;
    function int value(); return 2; endfunction
  endclass
  initial begin
    automatic derived obj = new;
    automatic base p = obj;
    $display(p.value());
  end
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-TB-005 demo.sv
```

**11 行 14 列** に `KL-TB-005` が 1 件（`advice`、終了値 `0`）。関連位置はハンドルの宣言（10 行 20 列）、解決先の基底メソッド（3 行 18 列）、派生メソッド（6 行 18 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 実体に応じて処理する | 対照例では基底メソッドを `virtual` にします。戻り値は 2 になります。他の派生クラスの同名メソッドも影響を受けます。 |
| 基底の処理を固定する | 基底側の契約を明記し、派生側の異なる処理には別名を与えると、意図せずオーバーライドと思い込むのを防げます。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -2,3 +2,3 @@
   class base;
-    function int value(); return 1; endfunction
+    virtual function int value(); return 1; endfunction
   endclass
```

**確認方法**　同じオブジェクトを基底型と派生型の変数から呼んだとき、結果が同じであるべきかを確認します。

## 検出範囲と根拠

- **検出条件**　直接の派生型から基底型のローカル自動変数を初期化し、派生側にも同名の実装がある非 virtual メソッドを呼ぶ場合。
- **対象外・限界**　virtual 呼び出し、派生型のハンドル、同名メソッドのない派生クラス。一般的な実行時のオブジェクト追跡は行いません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| ハンドルの宣言型 | `handleType` | `base` |
| 初期化に使う型 | `initializerType` | `derived` |
| メソッド | `method` | `value` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 8、13 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#tb-options) · [実装](../../../src/tb_optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-TB-006　未代入のクラスハンドルを参照](KL-TB-006.md) · [KL-UVM-002　compare の不一致を合否に反映しない](KL-UVM-002.md)

---

[← KL-TB-004](KL-TB-004.md) · [索引](README.md) · [KL-TB-006 →](KL-TB-006.md)
