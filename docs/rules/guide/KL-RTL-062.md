# KL-RTL-062　リセット中に完了する APB 転送

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#handbook)　／　`rtl` · `--check` · **助言**

周辺回路のリセット中も `pready` が 1 になると、要求側は書き込みが終わったと判断します。レジスタはリセット値を保つため、書いた値は残りません。要求側と周辺回路のリセット解除が同時でない構成で起こります。

![リセットを見ない の場合は pready = 1 → 書き込み完了 → 00。rst_n で抑える の場合は pready = 0 → 待ち続ける → 5A。リセット中に 5A の書き込みが始まり、解除後まで要求を保持する場合です。](figures/KL-RTL-062.svg)

## 検出例

`demo.sv`

```systemverilog
module demo(input logic clk, rst_n, psel, penable, pwrite,
            input logic [7:0] pwdata, output wire pready, output logic [7:0] level);
  assign pready = psel && penable;
  always_ff @(posedge clk)
    if (!rst_n) level <= 8'd0;
    else if (pready && pwrite) level <= pwdata;
endmodule
```

```sh
build/kirima-lint --profile rtl --check KL-RTL-062 --lang ja demo.sv
```

**3 行 19 列** に `KL-RTL-062` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| リセットの解除時期が要求側と異なる | `pready` をリセット中に 0 にします。要求側は解除後に転送を完了します。 |
| 要求側も同じリセットで止まる | リセット中に要求が来ないことを検査で保証し、この規則を選びません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -1,7 +1,7 @@
 module demo(input logic clk, rst_n, psel, penable, pwrite,
             input logic [7:0] pwdata, output wire pready, output logic [7:0] level);
-  assign pready = psel && penable;
+  assign pready = rst_n && psel && penable;
   always_ff @(posedge clk)
     if (!rst_n) level <= 8'd0;
     else if (pready && pwrite) level <= pwdata;
 endmodule
```

## 検出範囲と根拠

`pready` という名前（接頭辞と `_o` は可）の連続代入を、リセットが有効な状態で評価します。レジスタのリセット値も使い、0 と確定しなければ指摘します。リセットを判定する手続きが `pready` を転送の受け付けに使う場合に限ります。同期リセットは名前に `rst` か `reset` を含むものを対象とし、常に 1 を返す設計は除きます。AMBA APB の違反を示すものではなく、転送を失わないための設計方針です。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `activeLow` | `true` |
| `ready` | `"pready"` |
| `reset` | `"rst_n"` |

[検証で定めた方針と修正](https://github.com/kurochan001/lsi-verification-handbook/commit/0c037651409e49317409a4bbba2622878dbd89c5) · [検証例](../../EVALUATION.ja.md#handbook) · [実装](../../../src/handbook_process.cpp) · [回帰試験](../../../tests/test_handbook_rtl.py)

---

[← KL-RTL-061](KL-RTL-061.md) · [索引](README.md) · [KL-SYNTH-001 →](KL-SYNTH-001.md)
