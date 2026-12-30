# 既知の指摘と除外の管理

[English](POLICY.md) · [README](../README.ja.md) · [入力の JSON 定義](../schemas/policy.schema.json)

## 初回のレビュー

プロジェクトのルートから同じオプションで 2 回実行します。次の例ではどちらも警告 1 件のため終了値 1 です。

```sh
build/kirima-lint --profile rtl --format json tests/cases/shift.sv > report.json
build/kirima-lint --profile rtl --format baseline tests/cases/shift.sv > candidate.json
```

報告の位置と根拠を確認します。候補のうち未解決と認識している項目だけを残し、レビュー後に `baseline.json` として保存します。既存の採用済みファイルを出力先にするとシェルが先に内容を消すので、必ず別のパスに出力します。終了値 2 または 3 の場合、標準出力は解析未完了の報告です。候補として読み込めません。

```sh
build/kirima-lint --profile rtl --baseline baseline.json --format json tests/cases/shift.sv
```

毎回すべての指定入力を再解析します。既知の指摘は `known-debt` として残ります。既知の 1 件だけであれば `gate` は `pass`、`clean` は false、終了値は 0 です。新規の警告があれば終了値 1 です。

## 期限付きの除外

理由を確認した例外は `--waivers waivers.json` で与えます。以下は書式例です。`ruleId` と `fingerprint` はレビューした報告から対で転記します。同じ対象を baseline と除外の両方に登録すると入力エラーです。

```json
{
  "schema": "kirima-lint.waivers/1",
  "entries": [
    {
      "ruleId": "KL-RTL-001",
      "fingerprint": "0123456789abcdef0123456789abcdef",
      "reason": "この出力はゼロ埋めが仕様。境界値の試験で確認済み。",
      "reviewer": "RTL team",
      "expires": "2027-03-31"
    }
  ]
}
```

有効期限は UTC の指定日末までです。適用時は `waived` と審査情報を報告に残します。`policyNotes` には期限切れ（`expired`）、未使用の除外（`unused`）、一致しない既知の指摘（`unmatched`）、曖昧な一致（`ambiguous`）が入ります。未使用や不一致は解決済みの証明にはなりません。解析が失敗した場合は照合を行いません。

## 照合の範囲

- 規則、固定版 slang、構成、相対パス、指摘と関連宣言の行の内容、字下げを除く列位置、型などの根拠、取得できたインスタンスを使います。表示言語と行番号を変えても照合できます。同じ作業ディレクトリを基準に実行してください。
- 行内の変更や設定変更は再確認の対象です。物理範囲を取得できた複数行の式とマクロ呼び出しは、範囲内の改行や字下げも含めて照合します。旧版が先頭行だけで採用した指摘は再確認してください。範囲外の制御フローやマクロ定義全体の等価性は判定しません。行の識別には非暗号学的ハッシュを使用します。承認の真正性はプロジェクト側で管理してください。
- 同じ識別子が複数ある場合、候補から外してすべて新規扱いにします。元の位置を取得できない場合やエラーも除外できません。全件は通常の JSON 報告を参照してください。
- `slang/dynamic-cast-const` は同じ位置で成功と失敗を区別します。クラス間の変換では、元の診断をすべて解決済みの型で説明できた場合に `evidence.classPairs` の型の組を照合します。一つでも対応づけられなければ従来通り元の診断文の集合を使います。型の組を追加・削除した場合や旧版の照合キーから切り替える場合は再レビューしてください。
