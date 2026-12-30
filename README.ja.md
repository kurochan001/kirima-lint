# kirima-lint

本プロジェクトの開発に AI を利用しています。人が仕様と変更の採否を判断します。[AI 開発方針](AI_POLICY.ja.md)

商用シミュレータや比較・検証用の商用プログラムは実行・比較・リバースエンジニアリング・内部調査をせず、他者にも依頼しません。出力や診断は、第三者の結果、匿名化した要約、添付やリンクを含め、利用も投稿もしません。

[開発計画](docs/PLAN.ja.md) · [VS Code 連携計画](docs/PLAN.ja.md#vscode-plan) · [English](README.md) · [Development plan](docs/PLAN.md)

[開発の現在地](docs/PLAN.ja.md#prototype-status) · [保存済み報告の照合](docs/EDITOR.ja.md) · [解析設定を再利用する](docs/CONFIG.ja.md) · [回帰試験前の判定](docs/GATE.ja.md) · [SARIF](docs/SARIF.ja.md) · [指摘のレビュー](docs/REVIEW.ja.md)

kirima-lint は、合成用の Verilog / SystemVerilog RTL と検証用 SystemVerilog を対象とする静的検査ツールです。コンパイルが通っても、意図と違う回路になったり、テストが不具合を見逃したりする記述を実行前に指摘することを目指します。

**開発版をソースからビルドできます。** 初期の RTL とテストベンチの検査を試せます。配布用バイナリはまだありません。

## ビルドと実行

CMake 3.28 以降、C++20 対応コンパイラ、Python 3.9 以降、Git が必要です。入力の SHA-256 計算には macOS で CommonCrypto、それ以外では OpenSSL の開発用ファイル（Ubuntu では `libssl-dev`）を使います。初回の構成時に固定版の slang と依存ライブラリをダウンロードします。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
build/kirima-lint --profile rtl tests/cases/shift.sv
build/kirima-lint --profile tb --lang ja --format json tests/cases/compare.sv
```

末尾の 2 例は警告を 1 件ずつ出し、終了値 1 を返します。0 は合格、2 は入力・解析の未完了、3 はツールの失敗です。使えるオプションは `build/kirima-lint --help`、詳細は[規則票](docs/rules/README.ja.md)と [JSON 定義](schemas/report.schema.json)を参照してください。

`-f` で指定したファイルリストのパスは、そのリストの場所を基準に解決します。リスト内で `-I`、`-D`、`-G`、`+incdir+`、`+define+`、入れ子の `-f` を使用できます。既定はファイルごとに別のコンパイル単位です。`--single-unit` でまとめます。`mixed` で範囲を指定しない場合は共通検査のみです。

同じ構成の中で RTL とテストベンチを分けて検査するには次のように指定します。例では 2 件の警告を出します。

```sh
build/kirima-lint --profile mixed --rtl-dir tests/editor/rtl --tb-dir tests/editor/tb \
  --format json tests/editor/rtl/shift.sv tests/editor/tb/check.sv
```

`--rtl-dir`、`--tb-dir`、`--shared-dir` は繰り返し指定できます。実パスで最も深いディレクトリが優先され、`--external-dir` があればその配下は常に外部です。混在時は共有・未分類・外部に共通検査だけを適用します。指定した RTL または TB の区分に入力がない場合は未完了になります。ヘッダーは自分のパス、マクロは呼び出し元で分類します。JSON の `inputs[].role` で確認できます。ファイル順比較は `tb` 専用です。

既定の時間単位と精度は `--timescale 1ns/1ps` で指定できます。`--external-dir vendor` を指定すると、外部の指摘を JSON の `scope` と `counts` で分けます。警告・エラーは合否にも反映されます。

記述規約による助言は `--check KL-RTL-005` などで個別に選択できます。

`--tidy NoCaseX` などで同じ解析結果に slang-tidy の検査を追加できます。助言だけなら合格です。組み込みを省くには構成時に `-DKL_WITH_TIDY=OFF` を指定します。slang と slang-tidy の原文は英語で保持します。

既知の指摘は `--baseline`、期限付きの除外は `--waivers` で管理します。[初回のレビューと差分検査](docs/POLICY.ja.md)に設定例があります。

### 保存報告とスキーマも検証する場合

Python の `jsonschema` がない場合、保存報告の一部のテストはスキップされます。CTest は CMake の構成時に選んだ Python を使います。次の例でテスト用の環境を指定できます。

```bash
python3 -m venv build/venv
build/venv/bin/python -m pip install jsonschema==4.25.1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE="$PWD/build/venv/bin/python"
cmake --build build --parallel 4
KL_FULL_MATRIX=1 ctest --test-dir build --output-on-failure
```

[SARIF の検証](docs/SARIF.ja.md)も含めるには、上の Python 環境を指定し、CTest の実行前に `KL_SARIF_SCHEMA` を公式スキーマのローカルファイルの絶対パスに設定してください。

### メモリ検査を含める場合

Clang または GCC と対応ランタイムのある環境では、AddressSanitizer と UndefinedBehaviorSanitizer を有効にして CLI とソースからビルドする依存関係を検査できます。通常のビルドと分けてください。macOS の CI 設定ではこの組み合わせを使います。

```bash
cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Release -DKL_SANITIZE=ON -DKL_WITH_TIDY=OFF
cmake --build build-sanitize --parallel 3
ctest --test-dir build-sanitize --output-on-failure
```

解析に指定した言語版、トップ、パラメーター、時間単位が slang の実効設定に反映されない場合は、内部エラー（終了値 3）として扱います。ビルド条件を変えたときは [CLI の回帰試験](tests/test_cli.py)も実行してください。

## どんなときに役立つか

例えば、スコアボードに次の比較があるとします。

```systemverilog
if (got != exp) $error("mismatch");
```

`got` が `8'b0000_000x`、`exp` が `8'b0000_0000` なら、比較結果は X になり、エラーを報告しません。ここで確認したいのは、**X/Z を一つでも含めば不合格にするか、同じ位置の X/Z 同士は一致とするか**です。それによって、`$isunknown` での検査を加えるか、`!==` で比較するかが変わります。

## 最初の四つの診断

| ID | 注意する記述 | 診断で示すこと |
|---|---|---|
| `KL-RTL-001` | `sample[7:0] >>> 1` | 符号付きの信号でも、部分選択で符号なしになる箇所 |
| `KL-TB-001` | `if (got != exp)` | 4 値の比較でエラー報告に入らない入力例 |
| `KL-RAND-001` | `assert (tr.randomize())` | アサーション式の評価を省く設定で、刺激生成も消える可能性 |
| `KL-RAND-002` | `randomize() with { addr == addr; }` | 両辺が同じメンバーを指し、呼び出し側の値が使われない理由 |

上の 4 件を実装しました。シフトの例は `rtl`、残りは `tb` で検査します。関連する slang の警告は 1 件にまとめ、元の ID と位置を JSON に残します。`--profile rtl --synthesis portable` で遅延、動的な生成、ファイル入出力も検査できます。

[開発計画](docs/PLAN.ja.md) には、四つのコード例、合成方針と検証用の検査の切り分け、P0〜P7 の完了条件、誤検出の評価方法、VS Code・回帰試験・AI レビューとの連携案を記載しています。

[見落としやすい記述の検査計画](docs/PITFALLS.ja.md)では、29 項目の優先順位と、誤検出を避けるための対照例を紹介しています。

## ライセンス

Copyright (c) 2026 The kirima-lint Authors

別途記載がない限り、kirima-lint には [Apache License 2.0 with LLVM Exceptions](LICENSE)（`Apache-2.0 WITH LLVM-exception`）を適用します。[日本語の参考訳](LICENSE.ja.md)と[閲覧用の英語版](LICENSE.md)もあります。
