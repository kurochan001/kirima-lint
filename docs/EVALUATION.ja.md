# 固定版プロジェクトでの試行

[English](EVALUATION.md) · [開発計画](PLAN.ja.md) · [規則票](rules/README.ja.md)

2026-12-30、macOS arm64、Release ビルド、slang `9ab65473` で測定しました。静的解析の完了と件数の確認です。シミュレーション、DPI の実行、正誤の全件レビューは行っていません。

| 対象 | トップ | プロジェクト | 外部 UVM | 実時間 | 最大常駐メモリ |
|---|---|---:|---:|---:|---:|
| [UVM テンプレート](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | `tb_top` | 1,438 | 1,153 | 0.30 秒 | 211 MiB |
| [DDR](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | `tb_ddr_mc` | 1,105 | 1,153 | 0.27 秒 | 200 MiB |

- 両方とも `complete` は true、警告があるため終了値は 1。件数は警告と助言の合計です。時間とメモリは JSON 出力込みの 1 回の参考値です。レビュー前の件数から適合率は算出できません。
- 各リビジョンの `tb/sim.toml` 先頭の build と、対応する `docs/strategy/blocks.toml` の sources を使用しました。`--profile tb --timescale 1ns/1ps --top <トップ> --format json` に、Accellera UVM 2020.3.2 の src を `-I` と `--external-dir` の両方で指定。build の include を順に追加し、`uvm_pkg.sv`、RTL の sources、build の files の順で渡します。追加 define なし、ファイルごとに別のコンパイル単位です。
- DDR は既定時間単位を指定しないと `MissingTimeScale` 39 件で未完了でした。両プロジェクトの実行設定に合わせて上記の値を指定しました。個々のモジュール内の時間単位宣言を優先します。
- パラメータ化したクラスの `dynamic-cast-const` は型の組によって同じ位置で成功と失敗の両方が報告されます。位置と結果ごとにまとめ、元のメッセージは `originalDiagnostics` に保持します。集約後の総数は 4 回続けて一致しました。slang が返す特殊化ごとの内訳は変動するため、型の組が変わったときは再レビューします。
- テンプレートの乱数生成結果を確認関数に渡す箇所で破棄の誤報はありませんでした。プロジェクト内の独自の助言は `KL-TB-003` が順に 1 件と 7 件。余白を許容するかは未判定です。

## DDR の比較定数

同じ DDR の設計ファイル 14 件だけを `--profile rtl --top ddr_mc --timescale 1ns/1ps --check KL-RTL-011` で解析しました。[D6 の記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22)にある `mc_limits` の比較定数 15 箇所すべてに助言があり、同規則の他の指摘は 0 件でした。一時コピーで比較定数 15 箇所だけを 7 ビットから 8 ビットへ変更すると同規則の助言は 0 件になりました。両方に他の診断が 128 件あり、終了値は 1 です。これらの正誤は未判定です。

## RTL とテストベンチをまとめた解析

上記 2 案件の同じ入力・トップ・時間単位で `--profile mixed --rtl-dir rtl --tb-dir tb` と UVM の `--external-dir` を指定しました。追加検査は `KL-RTL-011`、`KL-UVM-001/002`、`KL-SVA-001/002`、`KL-COV-001` です。両方とも解析完了、警告があるため終了値 1 です。

| 案件 | 入力（RTL / TB / 外部） | 指摘（RTL / TB / 外部） | kirima-lint 独自規則の内訳 |
|---|---|---|---|
| テンプレート | 15 / 60 / 170 | 32 / 1,406 / 1,147 | TB に `KL-TB-003` が 1 件 |
| DDR | 14 / 77 / 170 | 143 / 977 / 1,147 | RTL に `KL-RTL-011` が 15 件、TB に `KL-TB-003` が 7 件 |

各入力の分類と指摘の内訳を照合しました。未分類は 0 件です。共通検査は全体に適用し、外部には専用規則を適用していません。指摘がない規則の網羅性や全件の正誤は未評価です。

## 混在構成の再現と反復試験

[再現ツール](../tools/evaluate_projects.py)は Python 3.12 以降、`jsonschema==4.25.1`、Git、macOS または GNU の `/usr/bin/time` を使います。上記リビジョンを含むローカルのクローンと、展開済みの Accellera UVM 2020.3.2 を指定します。作業ツリーの状態には依存せず、各固定版を一時領域に展開し、UVM の 170 入力をパスと SHA-256 で照合します。ネットワークアクセスとシミュレーションは行いません。

```sh
python3 tools/evaluate_projects.py --cli build/kirima-lint --repeat 12 \
  --template ../kirimasim-uvm-template --ddr ../kirimasim-uvm-ddr \
  --uvm-src ../kirimasim-uvm-template/third_party/uvm/2020.3.2/src
```

2026-12-30、macOS arm64、Release、kirima-lint `f1ae31f` 相当のバイナリで測定しました。時間は CLI の起動から JSON 出力までの中央値、最大常駐メモリは 12 回の最大値です。Python の報告検証時間は含みません。

| 案件 | 解析完了 | 中央値 | 最大常駐メモリ | 同一条件で識別子が変化した指摘 |
|---|---|---|---|---|
| テンプレート | 12 / 12 | 0.442 秒 | 225 MiB | 0 |
| DDR | 12 / 12 | 0.503 秒 | 212 MiB | 0 |

以前は外部 UVM の `$cast` で同じ構成でも識別子が変わりました。型の特殊化を構文木から照合する[変更](POLICY.ja.md)後は全回一致しました。元の診断文の内訳には変動が残るため、報告全体のバイト一致は要求しません。DDR で対象とした既知 15 箇所は全件検出し、一時領域で幅を直した対照例では同規則 0 件でした。この 15 箇所以外の正誤は未判定です。ツールの終了値 0 は再現試験成功を示し、各 lint の合否は出力の `gate` に残します。
