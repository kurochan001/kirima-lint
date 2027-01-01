# 保存済みの lint 報告を照合する

[English](EDITOR.md) · [開発計画](PLAN.ja.md#vscode-plan) · [JSON 定義](../schemas/report.schema.json)

[共有例](../tests/editor/)をワークスペースのルートとします。報告を読むだけなら kirima-lint のビルドは不要です。次のコマンドは読取り専用で、Python 3.12 以降と CI と同じ `jsonschema==4.25.1` を使います。リポジトリのルートから実行します。

```sh
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json tests/editor/tb/report.ja.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/rtl/selected.json tests/editor/rtl/report.en.json
python3 tools/verify_report.py --root tests/editor \
  --selected tests/editor/random/selected.json tests/editor/random/report.ja.json
```

照合に成功すると終了値 0 で、UTF-16 に変換した範囲を出力します。3 例とも lint の判定は `fail` です。照合に失敗すると終了値 2 で、位置を出力しません。各ディレクトリに日英両方の報告があります。

| 入力 | 規則 | 対象 | 0 始まりの行、開始列、終了列 |
|---|---|---|---|
| [tb/check.sv](../tests/editor/tb/check.sv) | KL-TB-001 | `got != exp` | 2, 8, 18 |
| [rtl/shift.sv](../tests/editor/rtl/shift.sv) | KL-RTL-001 | `sample[7:0]` | 3, 13, 24 |
| [random/stimulus.sv](../tests/editor/random/stimulus.sv) | KL-RAND-001 | `tr.randomize()` | 8, 24, 38 |
| 同上 | KL-RAND-002 | `==` | 9, 23, 25 |

`check_known`、`b` への代入、`this.addr == local::addr` を使う 2 回目の乱数生成は対照例です。1 回目の呼び出しからは `assert`、制約の `==` からは両辺の `addr`、クラスのメンバー宣言、呼び出し側の宣言へ移動できます。日英の短文は `summary` にあります。

CLI での再生成時は順に警告 1 件、1 件、2 件で、いずれも終了値 1 です。テストでは生成結果と保存例を全項目で照合します。

```sh
cd tests/editor
../../build/kirima-lint --profile tb --lang ja --format json tb/check.sv
../../build/kirima-lint --profile rtl --lang en --format json rtl/shift.sv
../../build/kirima-lint --profile tb --lang ja --format json random/stimulus.sv
```

## 照合の手順

1. 選択した実行の `tool`、`profile`、`configuration`、`inputs`、指定時の `setupFiles` を独立して保管します。例では `selected.json` がこれに相当します。検査対象の報告から期待値を取り直すと別の実行を識別できません。ハッシュは一致を調べるための値で、発行元の証明はできません。
2. 版とスキーマを照合します。[回帰前の判定](GATE.ja.md)で保存した組には `reportSha256` と `exitCode` が必須です。報告の元のバイト列と CLI の終了値が一致することを確認します。`verify_report.py` は未完了の報告を拒否します。完了済みの `fail` では位置を確認できます。報告の文言はプレーンテキストとして扱います。
3. `configSha256` は `tool`、`profile`、`configuration` の 3 項目だけを持つオブジェクトの SHA-256 です。全階層でキーを昇順にし、配列順を保ち、空白・末尾改行なしの UTF-8 JSON にします。非 ASCII 文字をそのまま出力し、JSON で必要な文字をエスケープします。[実装例](../tools/verify_report.py)の `config_hash` を参照してください。表示言語と出力形式は含めません。ファイルリストは展開後の設定、baseline と除外は指定時に `policyFiles` のパスと内容のハッシュを使います。
4. CLI の作業ディレクトリをルートとし、`inputs` の全ソースとヘッダー、指摘管理ファイルの元のバイト列を照合します。SHA-256 は小文字 64 桁です。ファイルの追加による検索先の変更、ファイルリストの変更、リンク先の変更、除外期限の経過は再解析で確認します。範囲外のパス、未保存の編集、古い実行の結果では強調表示を見送ります。
5. `location` と `relatedLocations` は実ファイルの行と UTF-8 バイト列を 1 から数え、終了位置を含みません。タブは 1 バイト、先頭の BOM は 3 バイト、CRLF は 1 改行です。両端が文字境界にあることを確認し、先頭の BOM を除いて UTF-16 コード単位に変換します。`unmappedReason` または null の位置は、理由を示して移動を無効にします。UTF-8 として正しくないファイルでは、行頭から ASCII だけが続く位置に限って変換します。`verify_report.py` はそのファイルのほかの位置を、列を推測せず `source-encoding` として返します。

ソースに指定したパスと読み込み時の実ファイルが異なる場合、`configuration.sourceAliases` に指定名から実ファイル名への対応を記録します。作業ディレクトリ内のリンクはこの対応まで照合します。古い実ファイルが残っていても、別のファイルへの付け替えやルート外への移動は照合失敗です。分類用のディレクトリをリンクで指定したときも `configuration.directoryAliases` でリンク先を照合します。外部ディレクトリの優先と、最も深いディレクトリに対応する役割を再確認します。

ヘッダーを読み込むファイルの `inputs[].includes` は、展開後の指定名 `name` と解決先 `path` の組です。同じファイル内の同じ組は一つにまとめます。ガードで読み飛ばした参照も含みます。照合時は読み込み元のディレクトリから始め、次に `includeDirs` を順に調べます。元のヘッダーが残っていても、先に別のファイルが見つかると照合に失敗します。

[ヘッダー探索の回帰試験](../tests/test_saved.py)では、`lib/deps.svh` と同じ内容のファイルを `priority/deps.svh` に追加します。内容が同じでも参照先が変わるため、報告を作り直す必要があります。

![保存時は lib/deps.svh が選ばれる。後から priority/deps.svh が加わるとそちらが先に見つかるため、保存した報告は使わず再解析する。](images/include-order.ja.svg)

参照ツールではルート内の相対指定と通常のディレクトリ列を使ってください。ヘッダー名の絶対指定、システムヘッダー、探索に必要なワイルドカード指定、入力をたどれない古い報告では照合を見送ります。構成を確認して再解析してください。

[照合ツール](../tools/verify_report.py)は `checks`、入力の分類、集計、[既知・除外の一致](POLICY.ja.md)、合否と終了値の整合性も確認します。拡張側での未保存文書の管理、波線、ホバー、保存時実行は [kirimasim-vscode の計画](https://github.com/kurochan001/kirimasim-vscode/blob/a296db689e9060808015808275856f1d1411721a/docs/lint.ja.md)を参照してください。

### マクロの引数への移動

主位置が `unmappedReason: "macro"` でも、`relatedLocations` は個別に照合できます。引数の置換だけをたどり、解析したトークンと実ファイルのバイト列が一致するとき、呼び出し側の演算子や書式指定子へ移動できます。例えば `KL-TB-003` では条件の `?` と対応する `%s` を示します。マクロ定義から来た書式や文字列化で生成した書式にはこの方法で範囲を付けません。関連位置は移動専用です。[試験例](../tests/test_editor.py)では入れ子のマクロと複数引数を確認します。

## 比較の修正候補

`KL-TB-001` で、同じ幅の単純な信号名同士を 1 行で直接比較している場合、`remedies` の各項目に意図、影響、元の式、置換後の式を記録します。対象は新規のプロジェクト内の指摘です。関数の再実行やコメントの消失を避けるため、マクロやコメントを含む式、複雑な式は対象外です。

| ID | 選択の意味 | 影響 |
|---|---|---|
| `reject-unknown` | `$isunknown` でどちらの X/Z も検出 | 同じ X/Z 同士もエラーになる |
| `match-unknown` | `!==` で各ビットを比較 | 同じ未初期化値を見逃すことがある |

検証ツールは照合済みの式から許可する置換を再構成します。CLI と検証ツールはファイルを書き換えません。エディターでの適用には、候補の選択、差分確認、入力と文書版の再照合が必要です。適用後は同じ構成で再検査します。

## プロジェクト全体の例と修正プレビュー

[混在プロジェクト](../tests/editor/project/)では、同名の `rtl/check.sv` と `tb/check.sv` を区別します。日本語の保存例は `ja`、英語は `en` です。各言語の報告と照合情報を[回帰試験用の形式](GATE.ja.md)で保存しました。指摘管理ファイルの内容と期限はこの例だけのテストデータです。

```sh
p=tests/editor/project
python3 tools/verify_report.py --root "$p" --selected "$p/ja/selected.json" "$p/ja/report.json"
python3 tools/verify_report.py --root "$p" --selected "$p/ja/selected.json" \
  --finding 2 --preview reject-unknown "$p/ja/report.json"
```

| 番号 | 状態 | 照合結果 |
|---|---|---|
| 1 | `known-debt` | `rtl/check.sv` の部分選択から `rtl/sample.svh` の宣言へ移動できる |
| 2 | `new` | `tb/check.sv` の日本語と絵文字の後の比較。UTF-16 で行 5、列 20〜30（終了列を除く）。修正候補は 2 件 |
| 3 | `waived` | 同じ TB 内で X による見逃しを示す例。期限付きで除外し、候補は表示しない |

番号は元の `findings` の先頭を 1 と数えます。`--preview` には `reject-unknown` または `match-unknown` を指定します。入力・構成のハッシュとともに、その 1 件の対象範囲、意図、影響、変更前後の式を返します。ファイルは変更しません。[テスト](../tests/test_project.py)では一時コピーで各候補を適用し、古いプレビューの失効と、再解析で `gate` が `fail` から `pass` に変わっても既知と除外が残り `clean` が false になることを確認します。

### 同じ式で列番号が変わる理由

[`tb/check.sv` の 6 行目](../tests/editor/project/tb/check.sv#L6)では、`got != exp` の前に字下げと `/* 比較 🔍 */ if (` があります。先頭から式の直前までを数えると、UTF-8 で 26 バイト、UTF-16 で 20 コード単位です。

![指摘 2 の比較式は JSON では 6 行目の列 27 から 37、エディターでは行 5 の列 20 から 30。終了列は含みません。](images/source-range.ja.svg)

| 式の前にある文字 | UTF-8 バイト数 | UTF-16 コード単位数 |
|---|---:|---:|
| 空白・記号・`if` の ASCII 文字 | 16 | 16 |
| `比較` | 6 | 2 |
| `🔍` | 4 | 2 |
| **合計** | **26** | **20** |

報告は 1 始まりなので開始列は `26 + 1 = 27`、エディターは 0 始まりなので `20` です。式は ASCII で 10 文字あり、終了位置はどちらも閉じ括弧の直前です。
