# kirima-lint

本プロジェクトの開発に AI を利用しています。人が仕様と変更の採否を判断します。[AI 開発方針](AI_POLICY.ja.md)

[English](README.md)

[ビルドと実行](#ビルドと実行) · [規則票](docs/rules/README.ja.md) · [全 206 規則の図解](docs/rules/guide/README.md) · [解析設定](docs/CONFIG.ja.md) · [開発計画](docs/PLAN.ja.md) · [VS Code 連携計画](docs/PLAN.ja.md#vscode-plan)

[![CI](https://github.com/kurochan001/kirima-lint/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/kurochan001/kirima-lint/actions/workflows/ci.yml?query=branch%3Amain)
[![AI policy](https://github.com/kurochan001/kirima-lint/actions/workflows/ai-policy.yml/badge.svg?branch=main)](https://github.com/kurochan001/kirima-lint/actions/workflows/ai-policy.yml?query=branch%3Amain)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#ビルドと実行)
[![Linux](https://img.shields.io/badge/OS-Linux-FCC624?logo=linux&logoColor=black)](#ビルドと実行)
[![macOS](https://img.shields.io/badge/OS-macOS-000000?logo=apple&logoColor=white)](#ビルドと実行)
[![Apache-2.0 WITH LLVM-exception](https://img.shields.io/badge/license-Apache--2.0%20WITH%20LLVM--exception-blue)](LICENSE)

### 商用シミュレータおよびその他の商用EDAツールの取り扱い

商用製品のライセンス契約では、リバースエンジニアリング、競合製品の開発を目的とした利用、比較・評価結果の公開などが制限されている場合があります。

本プロジェクトでは、ライセンス契約への抵触を防ぎ、開発の独立性と検証の再現性を確保するため、個々の製品のライセンス条件にかかわらず、以下の行為を禁止します。

- 本プロジェクトの開発・調査・比較・検証を目的として、商用シミュレータやその他の商用EDAツールを実行すること
- これらの製品との動作・性能・実行結果の比較
- リバースエンジニアリングや内部動作の調査
- 上記の行為を第三者に依頼すること
- これらの製品の出力や診断情報を利用・投稿すること

第三者が取得した結果や、匿名化した抜粋・要約も禁止の対象です。ファイルの添付や外部リンクによる共有も禁止します。

実装や検証の根拠には、公開された規格・仕様、自作の最小再現例、解析解、独立した参照モデル、[プロジェクトが認めたオープンソースツール](docs/OPEN_SOURCE_TOOLS.ja.md)を使用してください。

## プロジェクトの概要

kirima-lint は、合成用の Verilog / SystemVerilog RTL と検証用の SystemVerilog を対象にした静的検査ツールです。コンパイルが通っても、符号が失われたり、テストで不一致を見逃したりする記述を実行前に指摘します。

**開発版 `0.1.0-dev` をソースからビルドできます。** 配布用バイナリはまだありません。[実装状況](docs/PLAN.ja.md#prototype-status) · [公開プロジェクトでの評価](docs/EVALUATION.ja.md)

![ソースと設定を基に slang と kirima-lint で検査し、指摘をまとめて判定をテキスト・JSON・SARIF で出力します。](docs/images/analysis.ja.svg)

## ビルドと実行

CMake 3.28 以降、C++20 対応コンパイラ、Python 3.12 以降、Git が必要です。入力の SHA-256 計算には macOS で CommonCrypto、それ以外では OpenSSL の開発用ファイル（Ubuntu では `libssl-dev`）を使います。初回の構成時に固定版の slang と依存ライブラリをダウンロードします。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
build/kirima-lint --profile rtl tests/cases/shift.sv
build/kirima-lint --profile tb --lang ja --format json tests/cases/compare.sv
```

末尾の 2 例は警告を 1 件ずつ出すため、終了値は `1` です。`0` は合格、`2` は入力・解析の未完了、`3` はツールの失敗です。オプションの一覧は `build/kirima-lint --help` で確認できます。

### プロファイルの選び方

| 検査したいもの | 指定 | このリポジトリで試せる例 |
|---|---|---|
| 設計の RTL | `--profile rtl`（既定） | [部分選択と右シフト](tests/editor/rtl/shift.sv) |
| テストベンチ | `--profile tb` | [X/Z を含む比較](tests/editor/tb/check.sv)、[乱数生成と制約](tests/editor/random/stimulus.sv) |
| RTL とテストベンチを一緒に展開 | `--profile mixed` とディレクトリ指定 | [混在構成](tests/editor/lint.toml) |

`-f` で指定したファイルリストのパスは、そのリストの場所を基準に解決します。リスト内で `-I`、`-D`、`-G`、`+incdir+`、`+define+`、`--single-unit`、入れ子の `-f` を使用できます。既定はファイルごとに別のコンパイル単位です。`--single-unit` でまとめます。

同じ構成の中で RTL とテストベンチを分けて検査するには次のように指定します。例では 2 件の警告を出します。

```sh
build/kirima-lint --profile mixed --rtl-dir tests/editor/rtl --tb-dir tests/editor/tb \
  --format json tests/editor/rtl/shift.sv tests/editor/tb/check.sv
```

`mixed` では、分類を指定しなかったファイルに共通検査だけを適用します。分類は JSON の `inputs[].role` で確認できます。ディレクトリを入れ子にする場合や外部ライブラリを含む場合は、[設定と分類の優先順](docs/CONFIG.ja.md)を参照してください。

既定の時間単位と精度は `--timescale 1ns/1ps` で指定できます。`--external-dir vendor` を指定すると、外部の指摘を JSON の `scope` と `counts` で分けます。警告・エラーは合否にも反映されます。

### 206 規則から検査を選ぶ

| 対象 | 既定 | 個別に選択 | 合成方針 | 合計 |
|---|---:|---:|---:|---:|
| 設計 `rtl` | 3 | 68 | 3 | 74 |
| 検証 `tb` | 5 | 127 | 0 | 132 |
| 両方の合計 | 8 | 195 | 3 | **206** |

[規則 ID と検出例](docs/rules/guide/README.md)から必要な検査を選びます。複数の検査をまとめて試すには、[用途別の設定例 38 件](docs/CONFIG.ja.md#check-sets)を使えます。`mixed` ではディレクトリごとに役割を指定します。`KL-TB-008` のファイル順比較は `tb` 専用です。

各欄は kirima-lint 独自の規則数です。slang の共通診断と slang-tidy の検査は集計に含みません。

### 検査を追加する

既定の検査に加えて、次のオプションを指定できます。`--check` と `--tidy` は繰り返し指定できます。

| 目的 | 指定例 | 適用先 |
|---|---|---|
| 遅延・動的確保・ファイル操作を調べる | `--synthesis portable` | RTL |
| `always_comb` の代入前の読み出しを調べる | `--check KL-RTL-005` | RTL |
| `uvm_config_db::get` の戻り値の破棄を確認する | `--check KL-UVM-001` | テストベンチ |
| `$past` の履歴や cross の乱数依存を調べる | `--check KL-SVA-001 --check KL-COV-001` | テストベンチ |
| `casex` を探す | `--tidy NoCaseX` | slang-tidy を組み込んだビルド |

[規則一覧](docs/rules/README.ja.md#rule-index)で、既定の検査と選択式・実験中の検査を確認できます。助言だけなら合格です。slang と slang-tidy の原文は英語で保持します。slang-tidy を省くにはビルド構成時に `-DKL_WITH_TIDY=OFF` を指定します。

[RTL 設計品質の 4 検査](docs/rules/README.ja.md#rtl-quality)をまとめて試すには、[設定例](examples/rtl-quality.toml)と[入力例](examples/rtl-quality.sv)を使います。クロックの生成、リセットの極性、クロック間のバス転送、入力ポートの接続順に各 1 件の助言が出ます。終了値は 0 です。

```sh
build/kirima-lint --config examples/rtl-quality.toml --lang ja examples/rtl-quality.sv
```

[CDC（Clock Domain Crossing、クロックドメイン間の信号転送）](docs/rules/README.ja.md#cdc)を確認するには、[CDC 用の設定](examples/cdc.toml)と[入力例](examples/cdc.sv)を使います。マルチビット CDC（`017`）と、同期化後のリコンバージェンス（再収束、`019`・`020`）に各 1 件の助言が出ます。`017` は上の 4 検査と共通です。

```sh
build/kirima-lint --config examples/cdc.toml --lang ja examples/cdc.sv
```

テキスト表示では実際の信号名で経路を図示します。`KL-RTL-019` の例では、同じ `req` を別々の 2 段 FF で同期化し、出力を XOR（`^`）で再び組み合わせています。

```text
posedge src_clk         posedge dst_clk
[FF req] ---------+---> [FF a1] -> [FF a2] --+
                  |                          +-> [^]
                  +---> [FF b1] -> [FF b2] --+
```

次の 2 組は個別に選択することもできます。`--check KL-RTL-021` なら受信初段の分岐だけを追加します。

| 検査 | 実行例 | サンプルの結果 |
|---|---|---|
| [CDC の同期化経路](docs/rules/README.ja.md#cdc-stages)（`021`〜`024`） | `build/kirima-lint --config examples/cdc-stages.toml --lang ja examples/cdc-stages.sv` | 回路図付きの助言 4 件、終了値 0 |
| [RTL の更新と条件式](docs/rules/README.ja.md#rtl-behavior)（`025`〜`030`） | `build/kirima-lint --config examples/rtl-behavior.toml --lang ja examples/rtl-behavior.sv` | 助言 5 件と既存の型変換警告を含む 1 件、終了値 1 |

### kirimasim-tests から得た 11 規則

たとえば `grant` が `4'b01x0` でも `$onehot(grant)` は真です。`--profile tb --check KL-SVA-003` で、X/Z の検査が必要か確認したいアサーションを探せます。

[追加した 11 規則](docs/rules/README.ja.md#suite-pitfalls)はすべて既定で無効です。次の設定例では既定の検査に加えて、用途ごとの規則をまとめて実行します。`rtl.sv` と `tb.sv` はお手元のファイル名に置き換えてください。

| 設定例 | 実行コマンド | 確認する内容 |
|---|---|---|
| [RTL 2 規則](examples/rtl-pitfalls.toml) | `build/kirima-lint --config examples/rtl-pitfalls.toml rtl.sv` | 配列の添字の向き、連結内の加算で消える桁上がり |
| [TB 9 規則](examples/tb-pitfalls.toml) | `build/kirima-lint --config examples/tb-pitfalls.toml tb.sv` | プロセス、連想配列、合計の幅、乱数制約、アサーション、遷移ビン、トグル測定 |

### kirimasim-uvm-tests から得た 7 規則

[UVM の呼び出しと条件式](docs/rules/README.ja.md#uvm-contracts)を検査します。たとえば `start_item(null)` や、シーケンスの代わりにアイテム型を `default_sequence` に登録した箇所を探せます。[7 規則の設定例](examples/uvm-contracts.toml)を使う場合も、実際のプロジェクトのファイルリストに UVM ライブラリと必要なマクロ定義を含めてください。

```sh
build/kirima-lint --config examples/uvm-contracts.toml --lang ja -f tb.f
```

1 規則だけなら `--profile tb --check KL-UVM-006` のように指定します。[図解](docs/rules/guide/KL-UVM-006.md)の最小例は UVM のダウンロード不要です。[2 種類の UVM による評価](docs/EVALUATION.ja.md#uvm-contracts)も参照できます。

### kirimasim-formal-tests から得た SVA の 8 規則

[選択式の 7 規則](docs/rules/README.ja.md#sva-formal)で、前件やカバーを妨げる前提、制約同士の矛盾、判定時点の取り違えを調べます。例えば `a |=> ##1 b` で `b` を調べるのは、`a` が成立した 2 拍後です。

```sh
build/kirima-lint --config examples/sva-formal.toml --lang ja checks.sv
```

8 番目の `KL-SVA-012` は [特定版での判定時点の差](docs/EVALUATION.ja.md#sva-formal)を調べる助言です。`kirimasim-formal` フォーク `38d1670`（`svlang 6c25f24`）を検証するときに限り `--check KL-SVA-012` を追加します。8 規則とも既定では無効です。

### kirimasim-unr から得たカバレッジの 9 規則

[RTL の 6 規則と cover の 3 規則](docs/rules/README.ja.md#unr-coverage)で、未達になりやすい分岐、状態、トグルと、測定条件の矛盾や重複を調べます。たとえば `q == 2'd2 && q[0]` は同じサンプルで成立しません。

```sh
build/kirima-lint --config examples/rtl-unr.toml --lang ja dut.sv
build/kirima-lint --config examples/tb-unr.toml --lang ja checks.sv
```

いずれも選択式の助言です。RTL に `cover property` を書いた場合は、同じファイルに両方の設定を別々に適用します。[例題での測定結果](docs/EVALUATION.ja.md#unr-coverage)には、4 値でのみ通る分岐や、除外前に確認する点も示しています。

### kirimasim-uvm-ddr の変異試験から得た 10 規則

[RTL 6 規則とテストベンチ 4 規則](docs/rules/README.ja.md#ddr)で、行番号の比較漏れ、アドレスのビット順、クリア優先度、READY と書き込みマスク、実数時刻の丸め、検査の無効化を調べます。例えば `wstrb | {8{wlast}}` は、最終ビートで無効なバイトも有効にします。

```sh
build/kirima-lint --config examples/rtl-ddr.toml dut.sv
build/kirima-lint --config examples/tb-ddr.toml tb.sv
```

すべて既定では無効の助言です。[変異ごとの検出結果と再現手順](docs/EVALUATION.ja.md#ddr)で、設計仕様との照合が必要な例を確認できます。

### kirimasim-uvm-template の検証から得た 9 規則

[RTL 6 規則とカバレッジ 2 規則](docs/rules/README.ja.md#template)で、バイトマスク、DMA アドレス、レジスタの上位ビットや個別クリア、カバレッジの集計対象を確認します。例えば `base` と `index` の両方に同じ桁の 1 があると、ビット OR では加算の桁上がりが失われます。

```sh
build/kirima-lint --config examples/rtl-template.toml dut.sv
build/kirima-lint --config examples/tb-template.toml coverage.sv
```

9 番目の [DPI-C の互換性検査](examples/tb-template-074.toml)は kirimasim 0.7.4 向けです。すべて既定では無効の助言です。[5 構成と 40 件の変異での評価](docs/EVALUATION.ja.md#template)では、既存のクリア優先度とカウンタの検査も併用しています。

### kirima-uvm の検証から得た 12 規則

[設定・応答・レジスタ・記録の検査](docs/rules/README.ja.md#kirima-uvm)は、ライブラリを切り替えたときに動作が変わり得る箇所を示します。たとえば `set_show_max(0)` は Accellera UVM 2020.3.2 では不一致をすべて表示し、Kirima UVM の修正モードでは個別の表示を抑えます。どちらも比較結果は別に確認する必要があります。

```sh
build/kirima-lint --config examples/tb-kirima-uvm.toml --lang ja -f tb.f
```

`tb.f` に UVM のパッケージ、インクルード検索先と検査対象を含めます。全件が選択式の助言です。1 件ずつ調べるには `--profile tb --check KL-UVM-013` のように指定します。[設定例](examples/tb-kirima-uvm.toml) · [両ライブラリでの評価](docs/EVALUATION.ja.md#kirima-uvm)

### kirimasim シリーズ 6 リポジトリから得た 11 規則

[検出条件と図解](docs/rules/README.ja.md#series-verification) · [事例と再現手順](docs/EVALUATION.ja.md#series-verification)

連続した要求への応答漏れ、検査したい条件をそのまま前提にした SVA、実行引数の指定漏れなどを調べます。すべて選択式の助言です。AMS 連携用の名前検査は、ブリッジを使う設計だけに指定できます。

```sh
build/kirima-lint --config examples/rtl-series.toml design.sv
build/kirima-lint --config examples/tb-series.toml tb.sv
build/kirima-lint --config examples/tb-ams.toml bridge.sv
```

### 信号の値、刺激の時刻、UVM の終了条件を調べる 10 規則

たとえば、加算の途中で失った桁上がりは、出力だけを広げても復元できません。`KL-RTL-053` は幅を広げた箇所から加算元をたどります。テストベンチでは、同じエッジでのリセット解除、`$setup` に対して早すぎるクロック、期待値の照合を残したままの終了などを調べます。

[10 規則の検出条件と図解](docs/rules/README.ja.md#verification) · [実例と再現手順](docs/EVALUATION.ja.md#verification)

```sh
build/kirima-lint --config examples/rtl-verification.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-verification.toml --lang ja -f tb.f
```

各規則は選択式です。リセット解除だけを調べるには `--profile tb --check KL-TB-023` を指定します。

### 検証環境の動作漏れを調べる 6 規則

[検出条件と図解](docs/rules/README.ja.md#runtime) · [評価と再現手順](docs/EVALUATION.ja.md#runtime)

検証環境が実行されても、監視や測定が働いていない記述を調べます。監視処理まで止める `disable fork`、リセット解除後に無効になるアサーション、一度もサンプルされない covergroup などです。すべて選択式の助言です。

```sh
build/kirima-lint --config examples/tb-runtime.toml --lang ja -f tb.f
```

`KL-COV-011` は解析した全ソースから `sample()` を探します。`tb.f` には検証環境全体を含めてください。

### RISC-V SoC の検証から得た 6 規則

タイマは期限と**一致したとき**に割り込みが保留され、PLIC は優先度がしきい値を**超えたとき**に通知します。RTL 用の設定で両方の境界を確認できます。TB 用の設定は未使用の CV-X-IF、1 サイクル固定応答の検査漏れ、失敗報告前の終了を調べます。

```sh
build/kirima-lint --config examples/rtl-riscv.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-riscv.toml --lang ja -f tb.f
```

kirimasim 0.7.5 VM の非収束に関係する `always_comb` の検査は[専用設定](examples/rtl-kirimasim-075.toml)に分けました。すべて選択式です。[6 規則の検出条件](docs/rules/README.ja.md#soc) · [修正前後と変異例の評価](docs/EVALUATION.ja.md#soc)

### LSI 検証手引きの検証結果から得た 10 規則

通し番号が一巡すると逆転する順序、リセット中に完了する APB 転送、出力が X でも合格する上限判定などを調べます。[LSI 検証手引き](https://github.com/kurochan001/lsi-verification-handbook)の例題で見つかった不具合と、ツールごとの動作の違いを基にしました。

```sh
build/kirima-lint --config examples/rtl-handbook.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-handbook.toml --lang ja -f tb.f
```

Verilator と Yosys で結果を誤る記述は、使うツールに合わせて [tb-verilator.toml](examples/tb-verilator.toml) と [tb-yosys.toml](examples/tb-yosys.toml) を選びます。すべて選択式の助言です。[10 規則の検出条件](docs/rules/README.ja.md#handbook) · [修正前後の比較](docs/EVALUATION.ja.md#handbook)

### 言語仕様で決まる値と実行順を調べる 11 規則

[検出条件と図解](docs/rules/README.ja.md#semantics) · [評価と再現手順](docs/EVALUATION.ja.md#semantics)

文法は正しくても、予想と違う結果になりやすい記述を調べます。たとえば `#(5 / 2)` は 2.5 ではなく 2 単位時間待ちます。一度しか評価されない静的変数の初期値、終わらない監視処理まで待つ `wait fork`、応答が来なくても失敗を報告しない `##[1:$]` なども対象です。すべて選択式の助言です。

```sh
build/kirima-lint --config examples/rtl-semantics.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-semantics.toml --lang ja -f tb.f
```

### kirimasim-tests の修正履歴とツールの差から得た 11 規則

[検出条件と図解](docs/rules/README.ja.md#suite-findings) · [修正前後の比較と実行結果](docs/EVALUATION.ja.md#suite-findings)

kirimasim-tests の Issue とテストの修正履歴、各ツールと規格の差の記録から、利用者のコードでも起こる誤りを選びました。`$finish` がなく終わらない試験、時間を進めずに続けた変更の見逃し、`void'($cast(…))` で捨てた失敗などを調べます。Icarus Verilog 13.0 と Verilator 5.052・5.054 がエラーなしで誤計算する記述も対象です。すべて選択式の助言です。

```sh
build/kirima-lint --config examples/rtl-suite.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-suite.toml --lang ja -f tb.f
```

### UVM ライブラリの動作の違いを調べる 7 規則

[検出条件と図解](docs/rules/README.ja.md#uvm-suite) · [3 種類のライブラリでの評価](docs/EVALUATION.ja.md#uvm-suite)

kirimasim-uvm-tests で分かった、規格と UVM ライブラリの動作の違いを基にしています。たとえば Accellera UVM 2020.3.2 は、`end_of_elaboration_phase` で `uvm_report_error` を呼んでも実行を続け、`uvm_reg_cbs` の `encode` と `decode` が変えた値を捨てます。`uvm_pkg` 内の virtual でないメソッドと同じ名前の宣言も調べます。

```sh
build/kirima-lint --config examples/tb-uvm-suite.toml --lang ja -f tb.f
```

すべて選択式です。6 件の `KL-UVM` は助言です。`KL-TB-054` は規格の文法にない `(this.r).owner` のような記述を調べるため警告になり、見つかると終了値は 1 です。

### kirimasim の検証と Issue から得た 15 規則

[検出条件と図解](docs/rules/README.ja.md#issues) · [評価と再現手順](docs/EVALUATION.ja.md#issues)

シミュレータ [kirimasim](https://github.com/kurochan001/kirimasim) の検証で出会った、間違えやすい記述を調べます。たとえば、自分の `input` 引数の変化を待つタスクは終わりません。`a[i + 1]` を使う `foreach` 制約では、最後の要素で `randomize()` が失敗します。`ignore_bins` が別のビンの値をすべて除くと、そのビンは消え、測っていなくてもカバレッジは 100% に届きます。すべて選択式の助言で、使うシミュレータを問いません。

```sh
build/kirima-lint --config examples/rtl-issues.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-issues.toml --lang ja -f tb.f
```

### 定数と X で決まってしまう比較を調べる 3 規則

[検出条件と図解](docs/rules/README.ja.md#constant) · [公開コードでの評価](docs/EVALUATION.ja.md#constant)

8 ビットの `cnt` を使う `~cnt == 0` は、32 ビットに広げてから反転するため、常に偽です。`125_000_000 * 30` は 32 ビットを超えて負の値になり、`data inside {8'h00, 'x}` はどの値でも成立します。公開コードで見つかったこの 3 つの形を調べます。

```sh
build/kirima-lint --config examples/rtl-constant.toml --lang ja -f rtl.f
build/kirima-lint --config examples/tb-constant.toml --lang ja -f tb.f
```

すべて選択式の助言です。

### 検査結果の使い方

| 目的 | 使うもの |
|---|---|
| 診断 ID や症状から、原因と対処の選び方を調べる | [全 206 規則の図解・検出例と対照例](docs/rules/guide/README.md) |
| 既知の指摘と期限付きの除外を区別する | [`--baseline` と `--waivers`](docs/POLICY.ja.md) |
| エディターで指摘箇所や修正候補を確認する | [保存済み JSON の照合](docs/EDITOR.ja.md) · [JSON 定義](schemas/report.schema.json) |
| 回帰試験の前に合否を判定する | [lint の判定と再確認](docs/GATE.ja.md) |
| ほかのツールに結果を渡す | [SARIF 2.1.0](docs/SARIF.ja.md) |
| 指摘を 1 件ずつ検討する | [根拠・修正候補・再検査の手順](docs/REVIEW.ja.md) |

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

`got` が `8'b0000_000x`、`exp` が `8'b0000_0000` なら、`!=` の結果は X です。`if` は真のときだけ分岐するため、`$error` は呼ばれません。

**同じ位置の X/Z 同士を一致とみなすか**で検査方法が変わります。表は最下位ビットだけを変え、ほかのビットはすべて 0 にした場合です。

| `got` と `exp` の最下位ビット | 元の `!=` の結果 | `!==` で比較 | X/Z を常にエラーにする |
|---|---|---|---|
| `0` と `0` | 0 | 一致 | 一致 |
| `1` と `0` | 1 | エラー | エラー |
| `X` と `0` | X（見逃し） | エラー | エラー |
| `X` と `X` | X（分岐せず） | 一致 | エラー |
| `X` と `Z` | X（見逃し） | エラー | エラー |

X/Z を一つでも含めばエラーにする場合は、[`check_known`](tests/editor/tb/check.sv) のように `$isunknown({got, exp})` で両辺を調べてから比較します。

## 最初に試す四つの診断

| ID | 注意する記述 | 診断で示すこと |
|---|---|---|
| [`KL-RTL-001`](docs/rules/guide/KL-RTL-001.md) | `sample[7:0] >>> 1` | 符号付きの信号でも、部分選択で符号なしになる箇所 |
| [`KL-TB-001`](docs/rules/guide/KL-TB-001.md) | `if (got != exp)` | 4 値の比較でエラー報告に入らない入力例 |
| [`KL-RAND-001`](docs/rules/guide/KL-RAND-001.md) | `assert (tr.randomize())` | アサーション式の評価を省く設定で、刺激生成も消える可能性 |
| [`KL-RAND-002`](docs/rules/guide/KL-RAND-002.md) | `randomize() with { addr == addr; }` | 両辺が同じメンバーを指し、呼び出し側の値が使われない理由 |

シフトの例には `rtl`、残りには `tb` を使います。関連する slang の警告は 1 件にまとめ、元の ID と位置を JSON に残します。

[29 項目の検査状況](docs/PITFALLS.ja.md)で各項目の有効化方法と対照例を、[開発計画](docs/PLAN.ja.md)で P0〜P7 の完了条件や VS Code・回帰試験との連携状況を確認できます。

## ライセンス

Copyright (c) 2026 The kirima-lint Authors

別途記載がない限り、kirima-lint には [Apache License 2.0 with LLVM Exceptions](LICENSE)（`Apache-2.0 WITH LLVM-exception`）を適用します。[日本語の参考訳](LICENSE.ja.md)と[閲覧用の英語版](LICENSE.md)もあります。
