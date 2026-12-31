# KL-SYNTH-002　RTL 内の動的配列・クラス生成

[全 50 規則](README.md) · [用語](README.md#glossary) · [合成方針](README.md#synth)　／　`rtl` · `--synthesis portable` · **警告**

`new[3]` は処理を実行した時点で 3 要素の動的配列を作ります。個数が定数でも、動的配列は生成前と生成後でサイズが変わります。ハードウェアでは容量、要素の初期状態、同時に使うポート数を決める必要があります。

![生成前のサイズが違う。固定長では添字と容量が宣言で決まる。動的配列 → 要素数 0 → new[3] → 要素数 3。固定長配列 → 宣言 [0:2] → 領域は固定 → 要素数 3。](figures/KL-SYNTH-002.svg)

## 検出例

`demo.sv`

```systemverilog
module demo;
  int values[];
  initial values = new[3];
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --synthesis portable demo.sv
```

**3 行 20 列** に `KL-SYNTH-002` が 1 件（`warning`、終了値 `1`）。関連位置はRTL プロセス（3 行 3 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 容量が固定 | 対照例の `values[0:2]` は最初から 3 要素を持ちます。添字の向きと、生成前にサイズ 0 を想定する処理の有無を確認します。 |
| 使用量だけが変動する | 上限付きの配列と有効数、満杯時の方針を設計します。クラスを使う刺激生成や参照モデルは TB に分離します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,4 +1,3 @@
 module demo;
-  int values[];
-  initial values = new[3];
+  int values[0:2];
 endmodule
```

**確認方法**　空、1 要素、最大数、上限超過の各場合で、値の寿命と必要な読み書きの回数を確認します。

## 検出範囲と根拠

- **検出条件**　`portable` 方針で RTL プロセス内の動的配列の生成とクラスのインスタンス生成を調べます。
- **対象外・限界**　宣言だけの場合や呼び出し先タスクの内部。固定長に書き換えた後のメモリ構成や初期化は判定しません。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 対象の構文 | `construct` | `dynamic array` |
| 合成方針 | `policy` | `portable` |
| プロセスの種類 | `process` | `Initial` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 7.5、8 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-defaults) · [実装](../../../src/rules.cpp) · [回帰試験](../../../tests/test_rtl.py)

## 関連規則

[KL-SYNTH-001　RTL プロセス内の遅延指定](KL-SYNTH-001.md) · [KL-SYNTH-003　RTL からのファイル入出力](KL-SYNTH-003.md)

---

[← KL-SYNTH-001](KL-SYNTH-001.md) · [索引](README.md) · [KL-SYNTH-003 →](KL-SYNTH-003.md)
