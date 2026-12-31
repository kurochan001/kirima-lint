# KL-TB-004　並列呼び出しで共有される static task の引数

[全 50 規則](README.md) · [用語](README.md#glossary) · [テストベンチ](README.md#tb)　／　`tb` · `--check` · **助言**

モジュール内の既定の static task は引数の保存領域を共有します。片方の `send(1)` が `#1` で待つ間に `send(2)` が同じ `x` を上書きすると、両方が 2 を読むことがあります。起動の順によっては逆もあります。

![send(1) の待機中に send(2) が引数を渡す、起こり得る順序の一例。共有領域 → x に 1 を格納 → x を 2 に上書き → 両方が 2 を読む。呼び出し別 → x (1) に 1 を格納 → x (2) に 2 を格納 → 各自が 1 と 2 を読む。](figures/KL-TB-004.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  task send(input int x);
    #1 $display(x);
  endtask
  initial fork
    send(1);
    send(2);
  join
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja --check KL-TB-004 demo.sv
```

**6 行 5 列** に `KL-TB-004` が 1 件（`advice`、終了値 `0`）。関連位置はタスクの宣言（2 行 8 列）、別の分岐（7 行 5 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 呼び出しごとのデータを保つ | 対照例の `task automatic` で引数を分離します。モジュール変数や明示した static 変数は引き続き共有されます。 |
| 共有資源を順番に使う | 逐次呼び出しや調停を検討します。引数を分離しても同じバスを同時に駆動する問題は残ります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,3 +1,3 @@
 module demo;
-  task send(input int x);
+  task automatic send(input int x);
     #1 $display(x);
```

**確認方法**　待ちの前後に読む変数を列挙します。1 と 2 がそれぞれ一度使われることと、使われる順序を別々に確認します。

## 検出範囲と根拠

- **検出条件**　同じ `fork` の別の枝が、引数を持つ同じモジュール内の static task を直接呼ぶ形。`calls` は検出した呼び出し数です。
- **対象外・限界**　引数なし、automatic、クラスメソッド、逐次呼び出し。別の呼び出しを経由した同時実行は保証しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 呼び出し箇所の数 | `calls` | `2` |
| 記憶領域の寿命 | `lifetime` | `static` |
| タスク | `task` | `send` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 6、9.3、13 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#tb-options) · [実装](../../../src/tb_optional.cpp) · [回帰試験](../../../tests/test_optional.py)

## 関連規則

[KL-TB-005　基底型から呼ぶ非 virtual メソッド](KL-TB-005.md) · [KL-TB-006　未代入のクラスハンドルを参照](KL-TB-006.md)

---

[← KL-TB-003](KL-TB-003.md) · [索引](README.md) · [KL-TB-005 →](KL-TB-005.md)
