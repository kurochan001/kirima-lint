# KL-RAND-002　インライン制約で隠れた同名の変数

[全 50 規則](README.md) · [用語](README.md#glossary) · [乱数生成と制約](README.md#rand)　／　`tb` · 既定 · **警告**

`with { addr == addr; }` の左右は両方とも乱数生成対象のメンバーです。2 値のこの例では常に成立し、呼び出し側の `8'h42` に固定されません。乱数生成が成功しても意図した値を得たとは限りません。

![左はメンバー。右の参照先が変わると制約に外側の値が入る。修飾なし → addr == addr → 同じメンバー → 値を限定しない。修飾あり → this.addr → == local::addr → 8'h42 に限定。](figures/KL-RAND-002.svg)

## 検出例

`demo.sv`

```systemverilog
module shadow;
  class item;
    rand bit [7:0] addr;
  endclass
  initial begin
    automatic item tr = new();
    automatic bit [7:0] addr = 8'h42;
    if (!tr.randomize() with { addr == addr; }) $fatal(1, "failed");
  end
endmodule
```

```sh
build/kirima-lint --profile tb --lang ja demo.sv
```

**8 行 37 列** に `KL-RAND-002` が 1 件（`warning`、終了値 `1`）。関連位置は左辺（8 行 32 列）、右辺（8 行 40 列）、メンバー宣言（3 行 20 列）、宣言（7 行 25 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 外側の値に固定する | 対照例の `this.addr` と `local::addr` で参照先を明示します。外側だけを修飾すると、もう片側の曖昧さについて警告が残り得ます。 |
| 固定しない | 自己比較を取り除き、必要な範囲や分布だけを制約します。環境側の変数を `requested_addr` などの別名にする方法もあります。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -7,3 +7,3 @@
     automatic bit [7:0] addr = 8'h42;
-    if (!tr.randomize() with { addr == addr; }) $fatal(1, "failed");
+    if (!tr.randomize() with { this.addr == local::addr; }) $fatal(1, "failed");
   end
```

**確認方法**　外側を 2 種類の値に変え、生成結果がそれぞれの値になるか、競合する既存制約で失敗しないかを確認します。

## 検出範囲と根拠

- **検出条件**　インライン制約の等値比較で両辺が同じメンバーを指し、外側に同名宣言がある場合。`outerDeclaration` と両辺の関連位置をたどります。同じ演算の元の診断を統合します。
- **対象外・限界**　外側に同名の変数がない場合や、左右が明示的に別の宣言を参照する場合。他の制約との両立は調べません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 隠しているメンバー | `member` | `addr` |
| 演算子 | `operator` | `==` |
| 外側の宣言列 | `outerDeclaration.column` | `25` |
| 外側の宣言行 | `outerDeclaration.line` | `7` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 18 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#kl-rand-002) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_tb.py)

## 関連規則

[KL-RAND-001　即時アサーションの中で刺激を生成](KL-RAND-001.md) · [KL-TB-005　基底型から呼ぶ非 virtual メソッド](KL-TB-005.md)

---

[← KL-RAND-001](KL-RAND-001.md) · [索引](README.md) · [KL-UVM-001 →](KL-UVM-001.md)
