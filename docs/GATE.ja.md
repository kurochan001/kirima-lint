# 回帰試験前に lint を判定する

[English](GATE.md) · [設定ファイル](CONFIG.ja.md) · [報告の照合](EDITOR.ja.md)

`tools/lint_gate.py` は指定されたローカルの CLI を 1 回起動し、標準出力に `lint` だけの JSON を返します。DUT のテストは起動しません。Python 3.12 以降と `jsonschema==4.25.1` を使います。

```sh
python3 tools/lint_gate.py run --root . --cli build/kirima-lint \
  --config tests/editor/lint.toml --out build/run-001
python3 tools/lint_gate.py check --root . --selected build/run-001/selected.json \
  build/run-001/report.json
```

この例は両方とも警告 2 件で終了値 1 です。2 番目のコマンドは保存済みの結果を照合するだけです。別の実行には新しい出力ディレクトリを指定してください。

## 合否の読み方

![解析や照合が未完了なら 2 または 3。完了後は新規の警告・エラーがあれば 1、なければ 0 です。](images/lint-gate.ja.svg)

| 終了値 | 判定 | 呼び出し側での扱い |
|---|---|---|
| 0 | pass | 実行方針に従って次へ進める。既知・除外・助言があれば `clean` は false |
| 1 | fail | lint の不合格。実行を止める場合は DUT のテストを未実行と記録 |
| 2 | incomplete | 設定・入力・解析の問題、照合不一致、既存の出力先を確認 |
| 3 | incomplete | CLI の起動、制限時間、内部処理、要求したツールの失敗を確認 |

合格でも指摘が残る例は、[`gate` と `clean` の対応表](POLICY.ja.md)を参照してください。

## 実行記録の保存と再確認

- `--cli` と `--out` は呼び出し元の作業ディレクトリ、`--config`、`--baseline`、`--waivers` は `--root` から解決します。プロジェクトの入力・外部ライブラリ・設定・指摘管理ファイルは照合対象のルート内に配置します。起動するファイルは信頼できるものを明示します。既定の CLI 制限時間は 300 秒です。
- 実行時の標準出力を `report.json` に保存します。完了して照合が取れた場合だけ `selected.json` に実行時の構成、入力、報告全体の SHA-256 と CLI の終了値を保存します。標準エラーがあれば `stderr.txt` に残します。既存のディレクトリには上書きしません。
- 再確認時は選択した実行の `selected.json` を信頼できる場所から渡してください。報告と照合情報の両方を書き換えられると、出所は保証できません。期限切れの除外や入力の変更は再検査が必要です。新しいヘッダーでインクルードの解決順が変わった場合も改めて実行してください。
- 実行記録には設計のリビジョンとともに `reportSha256`、`configSha256`、`gate`、`exitCode` と報告への参照を保存できます。kirimasim-regress と kirima-db への登録は行いません。
