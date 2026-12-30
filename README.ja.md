# kirima-lint

本プロジェクトの開発に AI を利用しています。人が仕様と変更の採否を判断します。[AI 開発方針](AI_POLICY.ja.md)

商用シミュレータや比較・検証用の商用プログラムは実行・比較・リバースエンジニアリング・内部調査をせず、他者にも依頼しません。出力や診断は、第三者の結果、匿名化した要約、添付やリンクを含め、利用も投稿もしません。

[開発計画](docs/PLAN.ja.md) · [VS Code 連携計画](docs/PLAN.ja.md#vscode-plan) · [English](README.md) · [Development plan](docs/PLAN.md)

kirima-lint は、合成用の Verilog / SystemVerilog RTL と検証用 SystemVerilog を対象とする静的検査ツールです。コンパイルが通っても、意図と違う回路になったり、テストが不具合を見逃したりする記述を実行前に指摘することを目指します。

**現在は P0（仕様検討中）です。** 実行ファイルやインストール手順はまだありません。以下は診断の提案です。

## どんなときに役立つか

例えば、スコアボードに次の比較があるとします。

```systemverilog
if (got != exp) $error("mismatch");
```

`got` が `8'b0000_000x`、`exp` が `8'b0000_0000` なら、比較結果は X になり、エラーを報告しません。ここで確認したいのは、**X/Z を一つでも含めば不合格にするか、同じ位置の X/Z 同士は一致とするか**です。それによって、`$isunknown` での検査を加えるか、`!==` で比較するかが変わります。

## 最初の四つの診断案

| ID | 注意する記述 | 診断で示すこと |
|---|---|---|
| `KL-RTL-001` | `sample[7:0] >>> 1` | 符号付きの信号でも、部分選択で符号なしになる箇所 |
| `KL-TB-001` | `if (got != exp)` | 4 値の比較でエラー報告に入らない入力例 |
| `KL-RAND-001` | `assert (tr.randomize())` | アサーション式の評価を省く設定で、刺激生成も消える可能性 |
| `KL-RAND-002` | `randomize() with { addr == addr; }` | 両辺が同じメンバーを指し、呼び出し側の値が使われない理由 |

最初の試作では、RTL のシフトとテストベンチの比較を一例ずつ扱います。slang の診断を再利用し、必要に応じて slang-tidy と独自の検査を組み合わせます。同じ原因の警告はまとめ、根拠と対処の選択肢を日英で示します。

[開発計画](docs/PLAN.ja.md) には、四つのコード例、合成方針と検証用の検査の切り分け、P0〜P7 の完了条件、誤検出の評価方法、VS Code・回帰試験・AI レビューとの連携案を記載しています。

[見落としやすい記述の検査計画](docs/PITFALLS.ja.md)では、29 項目の優先順位と、誤検出を避けるための対照例を紹介しています。

## ライセンス

Copyright (c) 2026 The kirima-lint Authors

別途記載がない限り、kirima-lint には [Apache License 2.0 with LLVM Exceptions](LICENSE)（`Apache-2.0 WITH LLVM-exception`）を適用します。[日本語の参考訳](LICENSE.ja.md)と[閲覧用の英語版](LICENSE.md)もあります。
