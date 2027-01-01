# KL-TB-029　未使用の CV-X-IF で応答を全ビット 0 に固定

[規則一覧](README.md) · [用語](README.md#glossary) · [検出条件](../README.ja.md#soc)　／　`tb` · `--check` · **助言**

コプロセッサがない構成で応答を全ビット 0 にすると、`compressed_ready` も `issue_ready` も上がりません。CPU が要求を出したときに拒否応答を受け取れず、待ち続ける場合があります。

![全ビット 0 の場合は valid = 1 → ready = 0 → 応答待ち。実行を拒否 の場合は valid = 1 → ready = 1 → accept = 0。圧縮命令・発行の各チャネルで、応答の成立と命令を引き受けるかの判断を分けます。](figures/KL-TB-029.svg)

## 検出例

`demo.sv`

```systemverilog
typedef struct packed {
  logic compressed_ready, issue_ready, register_ready;
  logic accept;
} response_t;
module cpu(output logic cvxif_req_o, input response_t cvxif_resp_i);
  assign cvxif_req_o = 1;
endmodule
module demo;
  cpu dut(, '0);
endmodule
```

```sh
build/kirima-lint --profile tb --check KL-TB-029 --lang ja demo.sv
```

**9 行 13 列** に `KL-TB-029` が 1 件（`advice`、終了値 `0`）。

## 設計意図で選ぶ

| 意図 | 対応と影響 |
|---|---|
| コプロセッサを接続しない | 採用版の定義に合わせ、必要な ready を立て、実行を拒否する応答を返します。例の応答型は説明のために簡略化しています。 |
| 実際に命令をオフロードする | 要求と応答を両方接続し、要求の受理条件と結果通知を検証します。固定応答に差し替えると実行経路を検証できません。 |

**対照例**　以下の差分を適用すると、この入力での指摘は 0 件です。

```diff
@@ -6,5 +6,6 @@
   assign cvxif_req_o = 1;
 endmodule
 module demo;
-  cpu dut(, '0);
+  cpu dut(, '{compressed_ready:1'b1, issue_ready:1'b1,
+             register_ready:1'b1, default:'0});
 endmodule
```

## 検出範囲と根拠

同じインスタンスの `cvxif_req_o` が未接続で、`cvxif_resp_i` がスカラーの `compressed_ready` と `issue_ready` を持つ packed struct のとき、全ビット 0 と評価できる接続を調べます。非定数、X/Z を含む値、応答の一部だけを 0 とする接続は対象外です。CPU 設定や要求の到達性は推定しません。

`--format json` を付けると、次の値を確認できます。

| `evidence` 内のフィールド | この例の値 |
|---|---|
| `compressedReady` | `false` |
| `issueReady` | `false` |
| `requestPort` | `"cvxif_req_o"` |
| `responsePort` | `"cvxif_resp_i"` |

[CV-X-IF · Compressed and issue interfaces](https://docs.openhwgroup.org/projects/openhw-group-core-v-xif/en/latest/x_ext.html) · [検証例](../../EVALUATION.ja.md#soc) · [実装](../../../src/soc_cvxif.cpp) · [回帰試験](../../../tests/test_soc_cvxif.py)

---

[← KL-TB-028](KL-TB-028.md) · [索引](README.md) · [KL-TB-030 →](KL-TB-030.md)
