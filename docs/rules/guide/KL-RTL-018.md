# KL-RTL-018　位置指定で入れ替わった入力ポート

[全 50 規則](README.md) · [用語](README.md#glossary) · [クロック・リセット・接続](README.md#clocks)　／　`rtl` · `--check` · **助言**

位置指定は宣言順で接続されます。例では呼び出し側の `stop` が内部の `start` に、`start` が内部の `stop` に届きます。同型なら幅の確認では気付けません。外側で `start=1, stop=0` のとき `ok` は 0 です。

![外側の start は 2 番目、stop は 1 番目の入力へ届く。](figures/KL-RTL-018.svg)

## 検出例

`demo.sv`

```systemverilog
module gate_req(input logic start, stop, output logic ok);
  assign ok = start && !stop;
endmodule
module demo(input logic start, stop, output logic ok);
  gate_req u(stop, start, ok);
endmodule
```

```sh
build/kirima-lint --profile rtl --lang ja --check KL-RTL-018 demo.sv
```

**5 行 14 列** に `KL-RTL-018` が 1 件（`advice`、終了値 `0`）。関連位置はもう一方の接続（5 行 20 列）、先の入力ポート（1 行 29 列）、後の入力ポート（1 行 36 列）です。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じ役割を直結する | 対照例の名前指定に直します。同じ刺激で `ok` は 1 に変わります。接続先のポート追加時にも対応を追えます。 |
| 役割を意図して交換する | `.start(stop), .stop(start)` と明示します。外側の信号名と内部での機能が違う理由をコメントに残します。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -4,3 +4,3 @@
 module demo(input logic start, stop, output logic ok);
-  gate_req u(stop, start, ok);
+  gate_req u(.start(start), .stop(stop), .ok(ok));
 endmodule
```

**確認方法**　両方が同じ値だと逆配線が隠れます。開始だけ、停止だけを別々にアサートして受信側の動作を確認します。

## 検出範囲と根拠

- **検出条件**　同じ型の入力 2 本の位置指定で、実信号の単純な名前が互いの仮ポート名と一致する組を 1 件ずつ示します。
- **対象外・限界**　名前指定、式、インスタンス配列、単に名前が違う接続。意図的な交差もあり得ます。

`--format json` を付けると、次の値を確認できます。

| 確認項目 | `evidence` 内のフィールド | この例の値 |
|---|---|---|
| 先の入力ポート | `firstPort` | `start` |
| 先の実信号 | `firstSignal` | `stop` |
| 後の入力ポート | `secondPort` | `stop` |
| 後の実信号 | `secondSignal` | `start` |
| 信号幅 | `width` | `1` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 23.3.2.1 節（関連する言語仕様） · [検出条件の一覧](../README.ja.md#rtl-quality) · [実装](../../../src/structure.cpp) · [回帰試験](../../../tests/test_quality.py)

## 関連規則

[KL-RTL-007　入力ポートのネットと変数](KL-RTL-007.md) · [KL-RTL-008　packed ベクタの添字方向の違い](KL-RTL-008.md)

---

[← KL-RTL-017](KL-RTL-017.md) · [索引](README.md) · [KL-RTL-019 →](KL-RTL-019.md)
