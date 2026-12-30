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

1. 選択した実行の `tool`、`profile`、`configuration`、`inputs`、指定時の `setupFiles` を独立して保管します。例では `selected.json` がこれに相当します。検査対象の報告から期待値を取り直すと別の実行を識別できません。ハッシュは一致を調べるための値で、発行元の証明はできません。
2. 版とスキーマを確認します。終了値 2・3 は未完了で `gate: "incomplete"` です。0 は合格、1 は不合格です。既知の指摘や除外があれば合格でも `clean` は false です。報告の文言はプレーンテキストとして扱います。
3. `configSha256` は `tool`、`profile`、`configuration` の 3 項目だけを持つオブジェクトの SHA-256 です。全階層でキーを昇順にし、配列順を保ち、空白・末尾改行なしの UTF-8 JSON にします。非 ASCII 文字をそのまま出力し、JSON で必要な文字をエスケープします。[実装例](../tools/verify_report.py)の `config_hash` を参照してください。表示言語と出力形式は含めません。ファイルリストは展開後の設定、baseline と除外は指定時に `policyFiles` のパスと内容のハッシュを使います。
4. CLI の作業ディレクトリをルートとし、`inputs` の全ソースとヘッダー、指摘管理ファイルの元のバイト列を照合します。SHA-256 は小文字 64 桁です。ファイルの追加による検索先の変更、ファイルリストの変更、リンク先の変更、除外期限の経過は再解析で確認します。範囲外のパス、未保存の編集、古い実行の結果では強調表示を見送ります。
5. `location` と `relatedLocations` は実ファイルの行と UTF-8 バイト列を 1 から数え、終了位置を含みません。タブは 1 バイト、先頭の BOM は 3 バイト、CRLF は 1 改行です。両端が文字境界にあることを確認し、先頭の BOM を除いて UTF-16 コード単位に変換します。`unmappedReason` または null の位置は、理由を示して移動を無効にします。

ソースに指定したパスと読み込み時の実ファイルが異なる場合、`configuration.sourceAliases` に指定名から実ファイル名への対応を記録します。作業ディレクトリ内のリンクはこの対応まで照合します。古い実ファイルが残っていても、別のファイルへの付け替えやルート外への移動は照合失敗です。

ヘッダーを読み込むファイルの `inputs[].includes` は、展開後の指定名 `name` と解決先 `path` の組です。同じファイル内の同じ組は一つにまとめます。ガードで読み飛ばした参照も含みます。照合時は読み込み元のディレクトリから始め、次に `includeDirs` を順に調べます。元のヘッダーが残っていても、先に別のファイルが見つかると照合に失敗します。

参照ツールではルート内の相対指定と通常のディレクトリ列を使ってください。ヘッダー名の絶対指定、システムヘッダー、探索に必要なワイルドカード指定、入力をたどれない古い報告では照合を見送ります。構成を確認して再解析してください。

検証ツールは保存済みファイルを扱います。拡張側での未保存文書の版管理、波線、ホバー、保存時実行は [kirimasim-vscode の計画](https://github.com/kurochan001/kirimasim-vscode/blob/a296db689e9060808015808275856f1d1411721a/docs/lint.ja.md)を参照してください。

## 比較の修正候補

`KL-TB-001` で、同じ幅の単純な信号名同士を 1 行で直接比較している場合、`remedies` の各項目に意図、影響、元の式、置換後の式を記録します。対象は新規のプロジェクト内の指摘です。関数の再実行やコメントの消失を避けるため、マクロやコメントを含む式、複雑な式は対象外です。

| ID | 選択の意味 | 影響 |
|---|---|---|
| `reject-unknown` | `$isunknown` でどちらの X/Z も検出 | 同じ X/Z 同士もエラーになる |
| `match-unknown` | `!==` で各ビットを比較 | 同じ未初期化値を見逃すことがある |

検証ツールは照合済みの式から許可する置換を再構成します。CLI と検証ツールはファイルを書き換えません。エディターでの適用には、候補の選択、差分確認、入力と文書版の再照合が必要です。適用後は同じ構成で再検査します。
