# KL-TB-030　アサーションが失敗を報告する前の終了

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`tb` · `--check` · **助言**

同じ立ち上がりでバスモニタが不一致を見つけ、`$finish` を呼びます。並行アサーションの失敗時の動作は Reactive 領域で実行されるため、アサーション側の記録が残らない可能性があります。

![即時終了 の場合は 不一致 → 終了 → 報告できない場合 → —。報告後に終了 の場合は 不一致 → 待機 → 失敗を報告 → 終了。モジュール内の #0 は Inactive で再開します。同じ時刻の Reactive より前です。](figures/KL-TB-030.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, issued, valid, expected);
  response: assert property (@(posedge clk) issued |=> valid)
    else $display("missing response");
  always @(posedge clk) begin
    if (valid !== expected) begin
      $display("monitor mismatch");
      $finish;
    end
  end
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-030 --lang ja demo.sv
```

**7 行 7 列** に `KL-TB-030` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| 同じエッジでの失敗を集める | 時間精度で 0 に丸められない待ち時間や後続の安全なエッジを使います。例の `#1` は検出条件を比較する最小例です。 |
| 終了処理をまとめる | モニタは不一致を記録し、報告完了を確認した管理処理から終了します。終了コードも検査してください。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -4,6 +4,7 @@
   always @(posedge clk) begin
     if (valid !== expected) begin
       $display("monitor mismatch");
+      #1;
       $finish;
     end
   end
```

## 検出範囲と根拠

同じモジュールとクロックエッジで、単純な含意の後件の 1 ビット信号と、`always` 内の `!=` または `!==` のオペランドが一致する場合を調べます。直接の失敗報告と終了処理に限定します。アサーションの前件が実際に成立したかは判定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `action` | `"$display"` |
| `clock` | `"posedge clk"` |
| `signal` | `"valid"` |

[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.4、16 節 · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_monitor.cpp) · [回帰試験](../../../tests/test_soc_monitor.py)

---

[← KL-TB-029](KL-TB-029.md) · [索引](README.md) · [KL-RAND-001 →](KL-RAND-001.md)
