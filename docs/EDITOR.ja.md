# 保存済みの lint 報告を照合する

[English](EDITOR.md) · [開発計画](PLAN.ja.md#vscode-plan) · [JSON 定義](../schemas/report.schema.json)

[共有例](../tests/editor/)をワークスペースのルートとします。報告を読むだけなら kirima-lint のビルドは不要です。次のコマンドは読取り専用で、Python 3.9 以降と CI と同じ `jsonschema==4.25.1` を使います。リポジトリのルートから実行します。

```sh
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json tests/editor/tb/report.ja.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/rtl/selected.json tests/editor/rtl/report.en.json
```

照合に成功すると終了値 0 で、UTF-16 に変換した範囲を出力します。両例とも lint の判定は `fail` です。照合に失敗すると終了値 2 で、位置を出力しません。各ディレクトリに日英両方の報告があります。

| 入力 | 1 件だけ出る規則 | 対象 | 0 始まりの行、開始列、終了列 |
|---|---|---|---|
| [tb/check.sv](../tests/editor/tb/check.sv) | KL-TB-001 | `got != exp` | 2, 8, 18 |
| [rtl/shift.sv](../tests/editor/rtl/shift.sv) | KL-RTL-001 | `sample[7:0]` | 3, 13, 24 |

`check_known` と `b` への代入は対照例です。CLI で再生成するには次の各コマンドを実行します。どちらも警告 1 件で終了値 1 です。テストでは生成結果と保存例を全項目で照合します。

```sh
cd tests/editor
../../build/kirima-lint --profile tb --lang ja --format json tb/check.sv
../../build/kirima-lint --profile rtl --lang en --format json rtl/shift.sv
```

## 照合の手順

1. 選択した実行の `tool`、`profile`、`configuration`、`inputs` を独立して保管します。例では `selected.json` がこれに相当します。検査対象の報告から期待値を取り直すと別の実行を識別できません。ハッシュは一致を調べるための値で、発行元の証明はできません。
2. 版とスキーマを確認します。終了値 2・3 は未完了で `gate: "incomplete"` です。0 は合格、1 は不合格です。既知の指摘や除外があれば合格でも `clean` は false です。報告の文言はプレーンテキストとして扱います。
3. `configSha256` は `tool`、`profile`、`configuration` の 3 項目だけを持つオブジェクトの SHA-256 です。全階層でキーを昇順にし、配列順を保ち、空白・末尾改行なしの UTF-8 JSON にします。非 ASCII 文字をそのまま出力し、JSON で必要な文字をエスケープします。[実装例](../tools/verify_report.py)の `config_hash` を参照してください。表示言語と出力形式は含めません。ファイルリストは展開後の設定、baseline と除外は指定時に `policyFiles` のパスと内容のハッシュを使います。
4. CLI の作業ディレクトリをルートとし、`inputs` の全ソースとヘッダー、指摘管理ファイルの元のバイト列を照合します。SHA-256 は小文字 64 桁です。ファイルの追加による検索先の変更、ファイルリストの変更、リンク先の変更、除外期限の経過は再解析で確認します。範囲外のパス、未保存の編集、古い実行の結果では強調表示を見送ります。
5. `location` と `relatedLocations` は実ファイルの行と UTF-8 バイト列を 1 から数え、終了位置を含みません。タブは 1 バイト、先頭の BOM は 3 バイト、CRLF は 1 改行です。両端が文字境界にあることを確認し、先頭の BOM を除いて UTF-16 コード単位に変換します。`unmappedReason` または null の位置は、理由を示して移動を無効にします。

検証ツールは保存済みファイルを扱います。拡張側での未保存文書の版管理、波線、ホバー、保存時実行は [kirimasim-vscode の計画](https://github.com/kurochan001/kirimasim-vscode/blob/a296db689e9060808015808275856f1d1411721a/docs/lint.ja.md)を参照してください。
