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

## 日本語と絵文字を含む行の座標

[混在プロジェクトの 6 行目](../tests/editor/project/tb/check.sv#L6)では、`got != exp` の前に `/* 比較 🔍 */` があります。行頭から式の直前までは UTF-8 で 26 バイト、UTF-16 で 20 コード単位です。[エディター用の変換](EDITOR.ja.md)では行と列の両方を 0 始まりにします。

![got != exp は JSON で 6 行 27〜37 列、SARIF で 6 行 21〜31 列、エディターで 5 行 20〜30 列。どの範囲も終了位置を含まない。](images/sarif-columns.ja.svg)

## 検証

[位置の組み合わせ試験](../tests/range_matrix.py)では、基本 4 規則についてエディター用に変換した位置と SARIF の URI・範囲を照合します。主位置と関連位置の両方が対象です。通常は 12 ケース、CI では次の指定で 720 ケースを実行します。

```sh
KL_FULL_MATRIX=1 ctest --test-dir build -R '^sarif$' --output-on-failure
```

幅 5 通り、日英、BOM の有無、LF・CRLF・CR、直接記述・入れ子のマクロ・ヘッダー・対照例を、RTL、比較、乱数生成の 3 例に適用します。幅 1 の右シフトでは、符号に関する警告を解消してもシフト量の警告が残ることを確認します。

[テスト](../tests/test_sarif.py)は JSON と終了値、規則、重大度、指摘管理の状態を比較します。CI は [OASIS のスキーマ](https://docs.oasis-open.org/sarif/sarif/v2.1.0/os/schemas/sarif-schema-2.1.0.json)をダウンロードして SHA-256 を固定値と照合し、`jsonschema` で検証します。手元では同じファイルの絶対パスを `KL_SARIF_SCHEMA` に指定すると検証を追加できます。

[混在構成](EVALUATION.ja.md)ではテンプレート 2,585 件、DDR 2,267 件で、JSON と SARIF の規則ごとの件数、合否、構成ハッシュが一致しました。両方でスキーマを検証しました。外部サービスの画面での表示は未確認です。
