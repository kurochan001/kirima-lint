# 指摘を 1 件ずつレビューする

[English](REVIEW.md) · [報告の照合](EDITOR.ja.md) · [実行の保存](GATE.ja.md)

`tools/review_report.py` は手元の報告と入力を照合し、選択した 1 件を `kirima-lint.review/1` の JSON にまとめます。Python 3.12 以降と `jsonschema==4.25.1` が必要です。モデルや外部サービスは呼び出しません。

```sh
python3 tools/review_report.py --root tests/editor \
  --selected tests/editor/tb/selected.json --finding 1 --lang ja \
  tests/editor/tb/report.ja.json
```

`--finding` は元の `findings` 配列の先頭を 1 と数えます。最初の 4 規則について、観測した事実、設計意図を確認する質問、候補と副作用、再検査の手順を分けます。未対応の規則、外部、既知、除外済み、位置不明の指摘には候補を出しません。報告の照合に失敗すると終了値 2 です。正常に出力できた場合の終了値 0 は lint 合格を意味しません。

設定値の一覧、ソース全文、元の警告文、除外の理由・担当者、機械適用用の置換文字列は転記しません。パス、型名、メンバー名は含むため、共有範囲は別途確認してください。

## 変更前後の照合

別々のソースツリーで [lint_gate.py](GATE.ja.md) を実行して、それぞれの報告と照合情報を保存します。変更前の報告を指定するコマンドに `--after-root <変更後のルート> --after-run <変更後の出力ディレクトリ>` を追加します。

`got` と `exp` の最下位ビットがともに X で、ほかのビットが一致する例です。[2 つの修正候補](EDITOR.ja.md#比較の修正候補)でエラーになる条件が異なります。図の右端は式の意味を示します。`review_report.py` が照合するのは変更後のファイル内容です。

![got と exp の最下位ビットがともに X で、ほかのビットが一致すると、reject-unknown はエラーを報告し、match-unknown は一致とする。どちらの候補ともファイル内容が一致しない変更は other-edit。](images/review-choices.ja.svg)

- 同じ構成の `KL-TB-001` で、照合済みの候補を 1 件だけ適用したバイト列と一致した場合は `reject-unknown` または `match-unknown` と表示します。
- 構成、指摘管理ファイル、設定ファイル、別の入力の変更を区別します。対象式の削除、2 値化、条件の無効化など、候補と一致しない変更は `other-edit` として確認を求めます。変更の良否は自動判定しません。
- 両方の報告と入力を照合できなければ比較しません。動作確認は `behaviorVerified: false` です。設計意図に合うことは対象のテストで確認してください。

[回帰試験](../tests/test_review.py)では意図別の候補、別の変更、方針だけの変更、判断保留を検証しています。独立した非公開事例での AI の修正精度は未評価です。
