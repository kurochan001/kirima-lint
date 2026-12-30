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

## 設定を組み合わせるとき

- `--config` は 1 回指定できます。表のキーだけを読みます。マクロは `"NAME"` または `"NAME=VALUE"`、パラメーターは `"NAME=VALUE"` の形で指定します。未知のキー、型の誤り、重複したキー、非対応の版は終了値 2 です。
- `parameters`、ファイルリスト、CLI を通じて、同名の `-G` 指定は 1 回に限ります。重複は `KL-INPUT` です。`-GW=8` のような単純名は、展開したトップの少なくとも一つに変更可能な値パラメーターが必要です。名前の誤り、型パラメーターだけの一致、別トップの同名 `localparam`、階層指定との競合で適用できないときは `KL-ELAB` とします。いずれも終了値 2、判定は未完了です。
- トップを限定するには `--top selected -GW=8` と指定します。子インスタンスの指定は `-Gtop.u.W=8` のように階層名を使い、解決は slang に委ねます。[対照試験](../tests/test_cli.py)では実際の幅変換も確認します。
- 設定の指定順にかかわらず、構成内のフラグ、`fileLists` の展開結果、`sources`、CLI の引数の順に適用します。配列内の順番は保ちます。CLI の `--profile`、`--std`、`--top`、`--timescale`、`--synthesis` が設定ファイルより優先されます。`--time-order` は全体で 1 回だけ指定できます。
- 出力形式、言語、baseline、除外は CLI で指定します。設定ファイルからシェル、別の設定ファイル、任意のコマンドを実行する機能はありません。
- `configSha256` は展開後の実効設定から計算します。同じ設定を CLI のみで与えても一致します。設定ファイルと全ファイルリストは JSON の `setupFiles` にパスと SHA-256 を記録します。保存時の照合ではコメントだけの変更でも古い報告を外してください。
