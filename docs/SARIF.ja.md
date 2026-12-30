# SARIF で検査結果を使う

[English](SARIF.md) · [README](../README.ja.md)

```sh
build/kirima-lint --profile tb --format sarif tests/editor/tb/check.sv > build/check.sarif
```

この例は警告 1 件、終了値 1 です。CLI は [OASIS SARIF 2.1.0](https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/sarif-v2.1.0-os.html) 形式を標準出力に書きます。アップロードは行いません。報告には診断文や除外理由などが含まれるため、外部に共有する前に内容を確認してください。

| CLI の終了値 | `invocations[0].executionSuccessful` | `runs[0].properties.gate` |
|---|---|---|
| 0 | true | pass |
| 1 | true | fail |
| 2 または 3 | false | incomplete |

- 各指摘に `ruleId`、`ruleIndex`、重大度、メッセージを記録します。助言は `note`、警告は `warning`、エラーは `error` です。未完了時のエラーは `toolExecutionNotifications` にも記録します。
- `properties` に検査範囲と合否を残します。完全な報告には JSON と同じ `configSha256` があります。既知の指摘は `baselineState: "unchanged"`、承認済みの除外は `suppressions` に理由を記録します。既知・除外の指摘も一覧に含みます。
- `%SRCROOT%` を CLI の作業ディレクトリに割り当ててください。URI は相対パスをパーセントエンコードしたものです。列は 1 始まりの UTF-16 コード単位で、先頭の BOM を除き、終了位置を含みません。ルート外のパス、マクロ、確定できない範囲では物理位置を省き、結果に理由を残します。位置必須の読み手で表示できない指摘は元の JSON で確認してください。修正案は SARIF に出しません。

## 検証

[テスト](../tests/test_sarif.py)は JSON と終了値、規則、重大度、指摘管理の状態を比較します。CI は [OASIS のスキーマ](https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/schemas/sarif-schema-2.1.0.json)をダウンロードして SHA-256 を固定値と照合し、`jsonschema` で検証します。手元では同じファイルの絶対パスを `KL_SARIF_SCHEMA` に指定すると検証を追加できます。

[混在構成](EVALUATION.ja.md)ではテンプレート 2,585 件、DDR 2,267 件で、JSON と SARIF の規則ごとの件数、合否、構成ハッシュが一致しました。両方でスキーマを検証しました。外部サービスの画面での表示は未確認です。
