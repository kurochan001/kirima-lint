# 解析設定を再利用する

[English](CONFIG.md) · [README](../README.ja.md) · [混在構成の実例](../tests/editor/lint.toml)

```sh
build/kirima-lint --config tests/editor/lint.toml --lang ja --format json
build/kirima-lint --config tests/editor/lint.toml --format sarif
```

両方とも RTL とテストベンチに 1 件ずつ警告を出し、終了値 1 になります。設定ファイルとファイルリストの相対パスは、それぞれを置いたディレクトリを基準にします。出力するパスは CLI の作業ディレクトリが基準です。

```toml
version = 1
profile = "mixed"
rtlDirs = ["rtl"]
tbDirs = ["tb"]
sources = ["rtl/shift.sv", "tb/check.sv"]
```

## 混在時の検査範囲

`mixed` ではファイルごとに検査範囲を決めます。上の例で `rtl/shift.sv` には `KL-RTL-001`、`tb/check.sv` には `KL-TB-001` が出ます。各入力の分類は JSON の `inputs[].role` で確認できます。

| TOML のキー | CLI | `role` | 適用する検査 |
|---|---|---|---|
| `rtlDirs` | `--rtl-dir` | `rtl` | 共通と RTL 用 |
| `tbDirs` | `--tb-dir` | `tb` | 共通とテストベンチ用 |
| `sharedDirs` | `--shared-dir` | `shared` | 共通のみ |
| `externalDirs` | `--external-dir` | `external` | 共通のみ。外部として別集計 |
| どの指定にも該当しない | — | `unclassified` | 共通のみ |

ディレクトリは複数指定できます。**外部指定が最優先**です。それ以外は実パスで最も深い指定を使います。例えば `rtl/shared` を共有にすれば、その配下のヘッダーは `rtl` から読み込んでも共有です。マクロは呼び出し元で分類します。外部の新規警告も合否に影響します。

[混在構成の回帰試験](../tests/test_mixed.py)では、図の各ディレクトリに `m.sv` を置き、すべてに同じ `if (a != b) $fatal;` を書いています。`KL-TB-001` が出るのは `tb/m.sv` だけです。

![tb の下で sub を共有、sub/rtl を RTL と指定すると、深い指定から適用する。vendor は外部指定が最優先で、tb2 は tb の外にある。](images/mixed-roles.ja.svg)

RTL または TB のディレクトリを指定しても、その分類の入力が 1 件もなければ解析は未完了になります。どちらも指定しない `mixed` は共通検査だけを実行し、JSON の `checks.rules` は `disabled` になります。`rtl` と `tb` の単独プロファイルでは、`--external-dir` で集計を分けてもそのプロファイルの検査を行います。

## 設定キーと CLI の対応

`version = 1` は必須です。上のディレクトリ指定はすべて文字列の配列です。

| 目的 | TOML のキー | 型 | CLI |
|---|---|---|---|
| 検査対象・言語版 | `profile`、`standard` | 文字列 | `--profile`、`--std` |
| トップ・時間単位 | `top`、`timescale` | 文字列 | `--top`、`--timescale` |
| 合成方針 | `synthesis` | 文字列 | `--synthesis` |
| 順序の比較用ファイルリスト | `timeOrder` | 文字列 | `--time-order` |
| 単一のコンパイル単位 | `singleUnit` | 真偽値 | `--single-unit` |
| インクルードの検索先 | `includeDirs` | 文字列の配列 | `-I` |
| マクロ・パラメーター | `defines`、`parameters` | 文字列の配列 | `-D`、`-G` |
| 追加の検査 | `optionalChecks`、`tidy` | 文字列の配列 | `--check`、`--tidy` |
| リスト・ソース | `fileLists`、`sources` | 文字列の配列 | `-f`、位置引数 |

## 検査の指定と制約

- `standard` は `"1800-2023"`（既定）、`"1800-2017"`、`"1364-2005"` から選びます。
- `synthesis = "portable"` には `rtl`、または `rtlDirs` を指定した `mixed` が必要です。既定は `"none"` です。
- `optionalChecks` には[対象に合う規則 ID](rules/README.ja.md#rule-index)を指定します。例えば冒頭の混在構成には `optionalChecks = ["KL-RTL-005", "KL-SVA-001"]` を追加できます。
- `timeOrder` は `tb` 専用です。[同じソースを異なる順序で並べたリスト](rules/README.ja.md#time-order)を指定すると `KL-TB-008` が有効になります。ID だけの指定では解析できません。

<a name="check-sets"></a>

## 用途別の設定例 38 件

`examples/` の TOML はプロファイルと追加検査を指定します。入力ファイルはコマンドで渡します。たとえば設計品質の 4 規則に再収束の 2 規則を加えて、同梱の CDC 回路を調べられます。

```sh
build/kirima-lint --config examples/rtl-quality.toml \
  --check KL-RTL-019 --check KL-RTL-020 --format json examples/cdc.sv
```

`configuration.optionalChecks` に `KL-RTL-015`〜`020` の 6 件が入り、`findings` には `017`・`019`・`020` の助言が 1 件ずつ出ます。終了値は 0 です。複数の設定例を使う場合は、必要な ID を 1 ファイルの `optionalChecks` にまとめるか、この例のように `--check` で追加します。

| 対象 | 設定ファイル | 主な用途 | 有効にする規則 |
|---|---|---|---|
| `rtl` | [rtl-quality.toml](../examples/rtl-quality.toml) | クロック・リセット・バス転送・ポート | `KL-RTL-015`〜`018` |
| `rtl` | [cdc.toml](../examples/cdc.toml) | マルチビット転送・再収束 | `KL-RTL-017`、`019`、`020` |
| `rtl` | [cdc-stages.toml](../examples/cdc-stages.toml) | 同期化初段と前後の論理 | `KL-RTL-021`〜`024` |
| `rtl` | [rtl-behavior.toml](../examples/rtl-behavior.toml) | 代入順・感度リスト・条件・添字 | `KL-RTL-025`〜`030` |
| `rtl` | [rtl-pitfalls.toml](../examples/rtl-pitfalls.toml) | 配列の向き・桁上がり | `KL-RTL-031`〜`032` |
| `rtl` | [rtl-unr.toml](../examples/rtl-unr.toml) | コードカバレッジの未達 | `KL-RTL-033`〜`038` |
| `rtl` | [rtl-ddr.toml](../examples/rtl-ddr.toml) | ビット範囲・優先順位・AXI | `KL-RTL-039`〜`044` |
| `rtl` | [rtl-template.toml](../examples/rtl-template.toml) | DMA・アドレス・レジスタ | `KL-RTL-045`〜`050` |
| `rtl` | [rtl-series.toml](../examples/rtl-series.toml) | 組み合わせループ・連続要求 | `KL-RTL-051`〜`052` |
| `rtl` | [rtl-verification.toml](../examples/rtl-verification.toml) | 桁上がりと高インピーダンス | `KL-RTL-053`〜`054` |
| `rtl` | [rtl-riscv.toml](../examples/rtl-riscv.toml) | RISC-V のタイマと PLIC の境界 | `KL-RTL-055`、`KL-RTL-057` |
| `rtl` | [rtl-kirimasim-075.toml](../examples/rtl-kirimasim-075.toml) | kirimasim 0.7.5 VM の選択回路 | `KL-RTL-056` |
| `rtl` | [rtl-handbook.toml](../examples/rtl-handbook.toml) | 順序番号・部分的な集計・再評価・リセット中の転送 | `KL-RTL-058`〜`062` |
| `rtl` | [rtl-semantics.toml](../examples/rtl-semantics.toml) | ストリームの配置 | `KL-RTL-063` |
| `rtl` | [rtl-issues.toml](../examples/rtl-issues.toml) | 待機中の変化とループ変数の共有 | `KL-RTL-064`〜`065` |
| `rtl` | [rtl-suite.toml](../examples/rtl-suite.toml) | 後にある代入、型のないパラメーター、ツールの差 | `KL-RTL-066`〜`069` |
| `rtl` | [rtl-constant.toml](../examples/rtl-constant.toml) | 広げてから反転する比較、32 ビットを超える定数 | `KL-RTL-070`〜`071` |
| `tb` | [tb-pitfalls.toml](../examples/tb-pitfalls.toml) | プロセス・配列・乱数・SVA・カバレッジ | `KL-TB-010`〜`012`、`KL-RAND-003`〜`004`、`KL-SVA-003`〜`004`、`KL-COV-002`〜`003` |
| `tb` | [uvm-contracts.toml](../examples/uvm-contracts.toml) | UVM 呼び出し・条件式 | `KL-UVM-004`〜`009`、`KL-TB-013` |
| `tb` | [sva-formal.toml](../examples/sva-formal.toml) | 前提条件・サンプル時点 | `KL-SVA-005`〜`011` |
| `tb` | [tb-unr.toml](../examples/tb-unr.toml) | 名前付き cover と測定条件 | `KL-COV-004`〜`006` |
| `tb` | [tb-ddr.toml](../examples/tb-ddr.toml) | 時刻計算・テストの判定 | `KL-TB-014`〜`017` |
| `tb` | [tb-template.toml](../examples/tb-template.toml) | カバレッジの集計 | `KL-COV-007`〜`008` |
| `tb` | [tb-template-074.toml](../examples/tb-template-074.toml) | DPI-C のスライス（kirimasim 0.7.4） | `KL-TB-018` |
| `tb` | [tb-kirima-uvm.toml](../examples/tb-kirima-uvm.toml) | UVM 設定・応答・レジスタ・記録 | `KL-UVM-010`〜`021` |
| `tb` | [tb-series.toml](../examples/tb-series.toml) | テストの入出力・観測と前提・カバレッジ | `KL-TB-019`〜`020`、`KL-COV-009`〜`010`、`KL-SVA-013`〜`016` |
| `tb` | [tb-verification.toml](../examples/tb-verification.toml) | 競合・入出力・タイミング・ストリーム・UVM | `KL-TB-021`〜`025`、`KL-UVM-022`〜`024` |
| `tb` | [tb-runtime.toml](../examples/tb-runtime.toml) | 走査・プロセス・乱数・無効な検査と測定 | `KL-TB-026`〜`028`、`KL-RAND-005`、`KL-SVA-017`、`KL-COV-011` |
| `tb` | [tb-riscv.toml](../examples/tb-riscv.toml) | CV-X-IF・終了処理・固定応答の監視 | `KL-TB-029`〜`030`、`KL-SVA-018` |
| `tb` | [tb-handbook.toml](../examples/tb-handbook.toml) | X を通す判定・固定幅の期待値・リセットの cover | `KL-TB-031`〜`032`、`KL-COV-012` |
| `tb` | [tb-verilator.toml](../examples/tb-verilator.toml) | Verilator 5.052 と 5.054 のシーケンス | `KL-SVA-019` |
| `tb` | [tb-yosys.toml](../examples/tb-yosys.toml) | Yosys 0.70 の階層参照 | `KL-SVA-020` |
| `tb` | [tb-semantics.toml](../examples/tb-semantics.toml) | 初期化・更新順・遅延・制約・応答待ち | `KL-TB-033`〜`040`、`KL-RAND-006`、`KL-SVA-021` |
| `tb` | [tb-issues.toml](../examples/tb-issues.toml) | タスクの引数・オブジェクトのメンバー・`disable`・ファイルの終わり・制約・除外されたビン・アサーションの動作 | `KL-TB-041`〜`046`、`KL-RAND-007`〜`010`、`KL-COV-013`、`KL-SVA-022`〜`023` |
| `tb` | [tb-suite.toml](../examples/tb-suite.toml) | 終了、見逃し、同期駆動、型変換、ツールの差 | `KL-TB-047`〜`053` |
| `tb` | [tb-uvm-suite.toml](../examples/tb-uvm-suite.toml) | kirimasim-uvm-tests で見つかった UVM ライブラリの動作 | `KL-TB-054`、`KL-UVM-025`〜`030` |
| `tb` | [tb-constant.toml](../examples/tb-constant.toml) | `inside` の集合に書いた X と Z | `KL-TB-055` |
| `tb` | [tb-ams.toml](../examples/tb-ams.toml) | AMS ブリッジの名前照合 | `KL-AMS-001` |

- 全 38 ファイルで重複を除くと 171 規則です。`KL-RTL-017` は設計品質と CDC の両方に含まれます。表の範囲表記を設定に使う際は、両端を含めて ID を 1 件ずつ列挙してください。
- [RISC-V SoC 用の設定](rules/README.ja.md#soc)では、`KL-SVA-018` の対象が 1 サイクル固定応答であることを確認してください。`KL-RTL-056` は kirimasim 0.7.5 VM 用で、ツールの版を自動判別しません。
- `tb-verilator.toml` と `tb-yosys.toml` は、表に示した版で測った動作を基にしています。別の版では[実測した形](rules/guide/KL-SVA-019.md)を確認してから選んでください。
- `rtl-suite.toml` と `tb-suite.toml` には、Icarus Verilog 13.0 用（`KL-RTL-068`、`KL-TB-050`）と Verilator 5.052・5.054 用（`KL-RTL-069`、`KL-TB-051`）が入っています。使わないツールの ID は外してください。
- 設定例に含まれない選択式検査 24 件は[規則一覧](rules/README.ja.md#rule-index)から選びます。[`KL-TB-008`](rules/guide/KL-TB-008.md) には `timeOrder` が必要です。[`KL-SVA-012`](rules/guide/KL-SVA-012.md) は `kirimasim-formal` フォーク `38d1670` 向けのため、一般向けの `sva-formal.toml` から外しています。
- [`KL-TB-018`](rules/guide/KL-TB-018.md) は kirimasim 0.7.4、[`KL-AMS-001`](rules/guide/KL-AMS-001.md) は kirimasim-ams のブリッジに限定して選びます。対象環境は自動判定しません。

## 設定を組み合わせるとき

例えば `files.f` に `a.sv` を列挙し、`lint.toml` で `fileLists = ["files.f"]`、`sources = ["b.sv"]`、`top = "old_top"` を指定します。`--config lint.toml --top new_top c.sv` で実行すると、トップは上書きされ、ソースは順に追加されます。結果は JSON の `configuration.top` と `configuration.sources` で確認できます。

![設定フラグ、ファイルリスト、sources、CLI 引数の順に処理する。例では top は new_top になり、ソースは a.sv、b.sv、c.sv の順。](images/config-order.ja.svg)

- `--config` は 1 回指定できます。表のキーだけを読みます。マクロは `"NAME"` または `"NAME=VALUE"`、パラメーターは `"NAME=VALUE"` の形で指定します。未知のキー、型の誤り、重複したキー、非対応の版は終了値 2 です。
- `parameters`、ファイルリスト、CLI を通じて、同名の `-G` 指定は 1 回に限ります。重複は `KL-INPUT` です。`-GW=8` のような単純名は、展開したトップの少なくとも一つに変更可能な値パラメーターが必要です。名前の誤り、型パラメーターだけの一致、別トップの同名 `localparam`、階層指定との競合で適用できないときは `KL-ELAB` とします。いずれも終了値 2、判定は未完了です。
- トップを限定するには `--top selected -GW=8` と指定します。子インスタンスの指定は `-Gtop.u.W=8` のように階層名を使い、解決は slang に委ねます。[対照試験](../tests/test_cli.py)では実際の幅変換も確認します。
- 設定の指定順にかかわらず、構成内のフラグ、`fileLists` の展開結果、`sources`、CLI の引数の順に適用します。配列内の順番は保ちます。CLI の `--profile`、`--std`、`--top`、`--timescale`、`--synthesis` が設定ファイルより優先されます。`--time-order` は全体で 1 回だけ指定できます。
- 出力形式、言語、baseline、除外は CLI で指定します。設定ファイルからシェル、別の設定ファイル、任意のコマンドを実行する機能はありません。
- `configSha256` は展開後の実効設定から計算します。同じ設定を CLI のみで与えても一致します。設定ファイルと全ファイルリストは JSON の `setupFiles` にパスと SHA-256 を記録します。保存時の照合ではコメントだけの変更でも古い報告を外してください。
