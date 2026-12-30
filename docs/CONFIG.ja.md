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

| 型 | キーと用途 |
|---|---|
| 整数 | `version = 1` は必須 |
| 文字列 | `profile`、`standard`、`top`、`timescale`、`synthesis`、`timeOrder`（比較用ファイルリストのパス） |
| 真偽値 | `singleUnit` |
| 文字列の配列 | `includeDirs`、`defines`、`parameters`、`rtlDirs`、`tbDirs`、`sharedDirs`、`externalDirs`、`optionalChecks`、`tidy`、`fileLists`、`sources` |

- `--config` は 1 回指定できます。表のキーだけを読みます。定義やパラメーターは `"NAME=VALUE"` の形で指定します。未知のキー、型の誤り、重複したキー、非対応の版は終了値 2 です。
- `parameters`、ファイルリスト、CLI を通じて、同名の `-G` 指定は 1 回に限ります。重複は `KL-INPUT` です。`-GW=8` のような単純名は、展開したトップの少なくとも一つに変更可能な値パラメーターが必要です。名前の誤り、型パラメーターだけの一致、別トップの同名 `localparam`、階層指定との競合で適用できないときは `KL-ELAB` とします。いずれも終了値 2、判定は未完了です。
- トップを限定するには `--top selected -GW=8` と指定します。子インスタンスの指定は `-Gtop.u.W=8` のように階層名を使い、解決は slang に委ねます。[対照試験](../tests/test_cli.py)では実際の幅変換も確認します。
- 設定の指定順にかかわらず、構成内のフラグ、`fileLists` の展開結果、`sources`、CLI の引数の順に適用します。配列内の順番は保ちます。CLI の `--profile`、`--std`、`--top`、`--timescale`、`--synthesis` が設定ファイルより優先されます。`--time-order` は全体で 1 回だけ指定できます。
- 出力形式、言語、baseline、除外は CLI で指定します。設定ファイルからシェル、別の設定ファイル、任意のコマンドを実行する機能はありません。
- `configSha256` は展開後の実効設定から計算します。同じ設定を CLI のみで与えても一致します。設定ファイルと全ファイルリストは JSON の `setupFiles` にパスと SHA-256 を記録します。保存時の照合ではコメントだけの変更でも古い報告を外してください。
