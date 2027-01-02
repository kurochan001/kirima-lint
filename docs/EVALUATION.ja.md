# 固定版プロジェクトでの試行

[English](EVALUATION.md) · [開発計画](PLAN.ja.md) · [規則票](rules/README.ja.md)

<a name="guide-checks"></a>

## 全 206 規則の掲載例を確認した結果

2027-01-02、[`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23) に今回の 18 規則を加えた版（slang `9ab65473`）で[図解ガイド](rules/guide/README.md)の各ページを検査しました。各規則のコードを独立した `demo.sv` に保存し、掲載コマンドに `--format json` を付けて実行しました。その後、同じページの差分を適用して再実行しました。[ファイル順の比較](rules/guide/KL-TB-008.md)のみ、掲載した補助ファイルも使います。

| ビルド | 検出例 206 件 | 対照例 206 件 | CTest |
|---|---|---|---|
| `KL_WITH_TIDY=ON` | 各 1 件（警告 16、助言 190） | すべて指摘なし | 111 / 111 合格 |
| `KL_WITH_TIDY=OFF` | 各 1 件（警告 16、助言 190） | すべて指摘なし | 111 / 111 合格 |

両構成で延べ 824 回の静的解析が完了し、検出例の規則 ID、位置、重大度と終了値が記載に一致しました。slang-tidy の個別検査は指定していません。警告と助言の内訳はこの入力での観測値です。同じ規則でも元の警告と統合すると重大度が変わる場合があります。掲載例の再現性と実案件での誤検出率は区別してください。

macOS（arm64）で `KL_FULL_MATRIX=1` と SARIF 2.1.0 スキーマを使いました。通常版は 722 テストを実行しました。slang-tidy なしの構成では CLI と slang の両方に ASan と UBSan を適用しました。slang-tidy が必要な `test_ff_temporary` だけがスキップ対象です。

### 追加 156 規則の評価資料

最初の 50 規則に加えた 17 グループを、評価した入力と検出条件の両方から確認できます。各節のリビジョンと測定日は当時のものです。外部プロジェクトの測定条件は、各節に記載しています。

[ビルド](../README.ja.md#ビルドと実行)後、追加 156 規則の掲載例を対象にした 17 組のテストだけを再実行できます。最初の 50 規則の掲載例はこのコマンドの対象外です。

```sh
ctest --test-dir build -R '_guides$' --output-on-failure
```

| 評価に使った事例 | 追加規則数 | 対象と除外 |
|---|---:|---|
| [配列・式・制約・検証記述](#suite-pitfalls) | 11 | [検出条件](rules/README.ja.md#suite-pitfalls) |
| [UVM 呼び出し・条件式](#uvm-contracts) | 7 | [検出条件](rules/README.ja.md#uvm-contracts) |
| [前提条件・判定時点](#sva-formal) | 8 | [検出条件](rules/README.ja.md#sva-formal) |
| [コードカバレッジと cover](#unr-coverage) | 9 | [検出条件](rules/README.ja.md#unr-coverage) |
| [DDR 変異試験](#ddr) | 10 | [検出条件](rules/README.ja.md#ddr) |
| [DMA・レジスタ・集計・DPI-C](#template) | 9 | [検出条件](rules/README.ja.md#template) |
| [UVM の設定・応答・レジスタ・記録](#kirima-uvm) | 12 | [検出条件](rules/README.ja.md#kirima-uvm) |
| [連続要求・観測・テスト終了・AMS 連携](#series-verification) | 11 | [検出条件](rules/README.ja.md#series-verification) |
| [加算器・同一エッジの競合・ファイル・タイミング・UVM](#verification) | 10 | [検出条件](rules/README.ja.md#verification) |
| [走査・プロセス・乱数・無効な検査と測定](#runtime) | 6 | [検出条件](rules/README.ja.md#runtime) |
| [RISC-V SoC・割り込み・バス監視](#soc) | 6 | [検出条件](rules/README.ja.md#soc) |
| [LSI 検証手引きの不具合とツールの違い](#handbook) | 10 | [検出条件](rules/README.ja.md#handbook) |
| [言語仕様で決まる値と実行順](#semantics) | 11 | [検出条件](rules/README.ja.md#semantics) |
| [修正履歴とツールの差](#suite-findings) | 11 | [検出条件](rules/README.ja.md#suite-findings) |
| [kirimasim-uvm-tests で見つかった UVM の動作](#uvm-suite) | 7 | [検出条件](rules/README.ja.md#uvm-suite) |
| [kirimasim の検証と Issue から得た記述](#issues) | 15 | [検出条件](rules/README.ja.md#issues) |
| [定数と X で決まる比較](#constant) | 3 | [検出条件](rules/README.ja.md#constant) |

<a name="earlier-trials"></a>

## 初期のプロジェクト評価と RTL レビュー

**[追加した RTL 16 規則の評価](#rtl-review)**　公開 2 案件では指摘の増減はありませんでした。設計意図を明記した自作例では、要対応 18 箇所をすべて検出しました。`017` と `020` を拡張する前は 16 箇所でした。

**混在構成の反復測定**　[`0dca157`](https://github.com/kurochan001/kirima-lint/tree/0dca1575f0fa0a41b7df1f870109d761c9678626) で 2 案件を各 2 構成、12 回ずつ解析しました。48 回すべて解析を完了し、警告による `gate: fail` でした。同じ構成で指摘の識別子が変わった回はありません。[再現手順と測定値](#mixed-trials)

2026-12-30、macOS arm64、Release ビルド、slang `9ab65473` で測定しました。静的解析の完了と件数の確認です。シミュレーション、DPI の実行、正誤の全件レビューは行っていません。

## 初回のテストベンチ単独プロファイル（`tb`）

| 対象 | トップ | プロジェクト | 外部 UVM | 実時間 | 最大常駐メモリ |
|---|---|---:|---:|---:|---:|
| [UVM テンプレート](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | `tb_top` | 1,438 | 1,153 | 0.30 秒 | 211 MiB |
| [DDR](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | `tb_ddr_mc` | 1,105 | 1,153 | 0.27 秒 | 200 MiB |

- 両方とも `complete` は true、警告があるため終了値は 1。件数は警告と助言の合計です。時間とメモリは JSON 出力込みの 1 回の参考値です。レビュー前の件数から適合率は算出できません。
- 各リビジョンの `tb/sim.toml` 先頭の build と、対応する `docs/strategy/blocks.toml` の sources を使用しました。`--profile tb --timescale 1ns/1ps --top <トップ> --format json` に、Accellera UVM 2020.3.2 の src を `-I` と `--external-dir` の両方で指定。build の include を順に追加し、`uvm_pkg.sv`、RTL の sources、build の files の順で渡します。追加 define なし、ファイルごとに別のコンパイル単位です。
- DDR は既定時間単位を指定しないと `MissingTimeScale` 39 件で未完了でした。両プロジェクトの実行設定に合わせて上記の値を指定しました。個々のモジュール内の時間単位宣言を優先します。
- パラメータ化したクラスの `dynamic-cast-const` は型の組によって同じ位置で成功と失敗の両方が報告されます。位置と結果ごとにまとめ、元のメッセージは `originalDiagnostics` に保持します。集約後の総数は 4 回続けて一致しました。slang が返す特殊化ごとの内訳は変動するため、型の組が変わったときは再レビューします。
- テンプレートの乱数生成結果を確認関数に渡す箇所で破棄の誤報はありませんでした。プロジェクト内の独自の助言は `KL-TB-003` が順に 1 件と 7 件。余白を許容するかは未判定です。

## DDR の比較定数

同じ DDR の設計ファイル 14 件だけを `--profile rtl --top ddr_mc --timescale 1ns/1ps --check KL-RTL-011` で解析しました。[D6 の記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22)にある `mc_limits` の比較定数 15 箇所すべてに助言があり、同規則の他の指摘は 0 件でした。一時コピーで比較定数 15 箇所だけを 7 ビットから 8 ビットへ変更すると同規則の助言は 0 件になりました。両方に他の診断が 128 件あり、終了値は 1 です。これらの正誤は未判定です。

## RTL とテストベンチをまとめた解析

上記 2 案件の同じ入力・トップ・時間単位で `--profile mixed --rtl-dir rtl --tb-dir tb` と UVM の `--external-dir` を指定しました。追加検査は `KL-RTL-011`、`KL-UVM-001/002`、`KL-SVA-001/002`、`KL-COV-001` です。両方とも解析完了、警告があるため終了値 1 です。

| 案件 | 入力（RTL / TB / 外部） | 指摘（RTL / TB / 外部） | kirima-lint 独自規則の内訳 |
|---|---|---|---|
| テンプレート | 15 / 60 / 170 | 32 / 1,406 / 1,147 | TB に `KL-TB-003` が 1 件 |
| DDR | 14 / 77 / 170 | 143 / 977 / 1,147 | RTL に `KL-RTL-011` が 15 件、TB に `KL-TB-003` が 7 件 |

各入力の分類と指摘の内訳を照合しました。未分類は 0 件です。共通検査は全体に適用し、外部には専用規則を適用していません。指摘がない規則の網羅性や全件の正誤は未評価です。

<a name="mixed-trials"></a>

## 混在構成の再現と反復試験

[再現ツール](../tools/evaluate_projects.py)は Python 3.12 以降、`jsonschema==4.25.1`、Git、macOS または GNU の `/usr/bin/time` を使います。上記リビジョンを含むローカルのクローンと、展開済みの Accellera UVM 2020.3.2 を指定します。作業ツリーの状態には依存せず、各固定版を一時領域に展開し、UVM の 170 入力をパスと SHA-256 で照合します。ネットワークアクセスとシミュレーションは行いません。

```sh
python3 tools/evaluate_projects.py --cli build/kirima-lint --repeat 12 \
  --template ../kirimasim-uvm-template --ddr ../kirimasim-uvm-ddr \
  --uvm-src ../kirimasim-uvm-template/third_party/uvm/2020.3.2/src
```

再測定では上のコマンドに `--format-control --policy-control` を付けました。両方とも計測後に一時コピーで実行します。2026-12-30、macOS arm64、Release ビルド `0dca157` で、CLI の起動から JSON 出力までの中央値と 12 回の最大常駐メモリを記録しました。Python の照合時間は含みません。[以前の測定記録](https://github.com/kurochan001/kirima-lint/blob/0dca1575f0fa0a41b7df1f870109d761c9678626/docs/EVALUATION.ja.md)

| 案件 | 解析完了 | 中央値 | 最大常駐メモリ | 識別子の変化 |
|---|---|---|---|---|
| テンプレート | 12 / 12 | 0.362 秒 | 224 MiB | 0 件 |
| DDR | 12 / 12 | 0.347 秒 | 213 MiB | 0 件 |

以前は外部 UVM の `$cast` で同じ構成でも識別子が変わりました。型の特殊化を構文木から照合する[変更](POLICY.ja.md)後は全回一致しました。元の診断文の内訳には変動が残るため、報告全体のバイト一致は要求しません。DDR で対象とした既知 15 箇所は全件検出し、一時領域で幅を直した対照例では同規則 0 件でした。この 15 箇所以外の正誤は未判定です。ツールの終了値 0 は再現試験成功を示し、各 lint の合否は出力の `gate` に残します。

## 書式と条件式の対応

上のコマンドに `--format-control` を追加すると、固定版のソースから `KL-TB-003` の `?` と `%s` の位置、左右のリテラルのバイト長、共通のビット幅を照合します。さらに一時コピーで両分岐を明示的に `string` に変換し、同じ構成で再検査します。

`f4df0ce` と `0dca157` で結果は一致しました。テンプレートと DDR に共通する 1 箇所は案件ごとに数えています。

| 案件 | 位置と幅が一致した助言 | うちマクロ引数 | 変換後の同規則 |
|---|---|---|---|
| テンプレート | 1 / 1 | 0 | 0 |
| DDR | 7 / 7 | 3 | 0 |

DDR の 3 件は一つの UVM マクロにあります。主位置は展開箇所のまま、[各引数の関連位置](EDITOR.ja.md)で区別できます。実際の出力や空白を許容するかどうかは未評価です。変換後もほかの警告で lint の判定は不合格です。

<a name="rtl-review"></a>

## 設計意図に沿った RTL 16 規則の評価

**2027-01-02 の再評価**　公開 2 案件の元の入力では、`KL-RTL-015`〜`030` を追加しても指摘箇所は変わりませんでした。別に用意した[イベント記録回路](../tests/projects/rtl_review.sv)では、要対応 18 箇所をすべて検出しました。意図した例外 4 箇所にも指摘が出ました。既定の検査は変更していません。

2026-12-31 の初回評価では 16 箇所を検出し、`017` の 39 行目と `020` の 66 行目を見逃しました。[Issue #2](https://github.com/kurochan001/kirima-lint/issues/2) でこの 2 形式に対応しました。同じ回路を拡張の確認にも使ったため、18 箇所の検出は未知の回路での検出率を示しません。

### 再現手順

[評価ツールの版 `4b1b54b`](https://github.com/kurochan001/kirima-lint/tree/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b)と [CLI の版 `a4c59d5`](https://github.com/kurochan001/kirima-lint/tree/a4c59d531dd44dd0419b1f899ab05fce4591b2d8)を初回評価に使いました。両版の CLI ソースは同じです。再評価では、同じ評価ツールと評価回路に、Issue #2 の変更（[`73f3689`](https://github.com/kurochan001/kirima-lint/commit/73f3689966fe4e88b3cdffdbb14f35d7d6592d0e)）を含む [`7903eb6`](https://github.com/kurochan001/kirima-lint/tree/7903eb621bcca0aedb0351912924d23bafd20a8c) の CLI を使いました。変更を含まない [`0834ce2`](https://github.com/kurochan001/kirima-lint/tree/0834ce2171f06f07fe459e18e5d08f26ead3d013) では初回と同じ 16 箇所の検出と 2 箇所の見逃しを再現しました。環境は macOS arm64、Release、slang `9ab65473`、slang-tidy 組み込みです。[混在構成の前提](#mixed-trials)を満たす環境で実行します。

```sh
python3 tools/evaluate_projects.py --cli build/kirima-lint --repeat 1 --rtl-review \
  --template ../kirimasim-uvm-template --ddr ../kirimasim-uvm-ddr \
  --uvm-src ../kirimasim-uvm-template/third_party/uvm/2020.3.2/src > rtl-review.json
```

1. **元の案件**　基準の 6 規則に 16 規則を加え、入力・設定ファイルが同じことを確認します。`rtlReview.comparison.byRule` に規則別の前後の件数と増減、`changedSites` に全規則の位置・重大度・対象範囲ごとの差を記録します。同数の移動や既存警告の統合も区別できます。
2. **評価回路**　各一時コピーのトップにだけ自作の回路を `bind` します。`rtlReview.probe` の `byRule` は分類ごとの行番号、`totals` は件数、`untested` は要対応例のない規則です。検査 ID、インスタンス、重大度、対象トークンの開始・終了バイト位置を照合します。重複や想定外の位置は評価エラーです。
3. **再現情報**　案件ごとの `revision` と `tool` に加え、CLI、UVM 入力、評価回路、構成のハッシュを保存します。`--repeat` は基準構成の回数です。追加比較と評価回路の解析は各 1 回で、所要時間の集計から除きます。ツールの終了値 0 は評価手順の完了を表します。

| 元の案件 | 基準 | 16 規則追加後 | 追加・消失した位置 | 両構成の判定 |
|---|---:|---:|---:|---|
| [テンプレート `acbef59`](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | 2,585 | 2,585 | 0 | 既存警告で不合格 |
| [DDR `d4a2cf4`](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | 2,267 | 2,267 | 0 | 既存警告で不合格 |

### 評価回路の 38 箇所

表のリンクは[固定版の回路](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv)の行番号です。両トップで同じ結果になったため、同じ事例は 1 回だけ数えました。要対応例のない規則は 0 件、対照例への指摘も 0 件です。元の 2 案件における精度と見逃し件数は全 16 規則で未評価です。

![要対応 18 箇所をすべて検出。意図した例外 4 箇所に指摘があり、対照 16 箇所は指摘なし。](images/rtl-review-sites.ja.svg)

| 規則 | 設計上の確認点 | 要対応を検出 | 意図した例外に指摘 | 見逃し | 指摘なしの対照例 |
|---|---|---:|---:|---:|---:|
| `KL-RTL-015` | 取得クロックの途中でイネーブルが変化 | [19](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L19) | — | — | [20](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L20) |
| `KL-RTL-016` | リセットを解除側のエッジで検出 | [24](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L24) | — | — | [26](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L26) |
| `KL-RTL-017` | ADC データの直接転送 | [35](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L35), [39](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L39) | [36](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L36) | — | [37](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L37) |
| `KL-RTL-018` | アラーム入力の入れ替え | [45](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L45) | [46](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L46) | — | [47](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L47) |
| `KL-RTL-019` | 同じトリガーを別々に同期化 | [64](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L64) | — | — | [67](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L67) |
| `KL-RTL-020` | 排他的な状態が受信側で合流 | [65](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L65), [66](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L66) | — | — | [68](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L68) |
| `KL-RTL-021` | 初段から割り込みと復帰先へ分岐 | [73](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L73) | — | — | [58](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L58) |
| `KL-RTL-022` | 同期化前のマスク演算 | [84](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L84) | — | — | [85](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L85) |
| `KL-RTL-023` | 安定時間に 1 周期必要な設計で逆エッジを使用 | [88](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L88) | — | — | [90](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L90) |
| `KL-RTL-024` | 受信直前に排他的な信号を演算 | [95](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L95) | — | — | [98](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L98) |
| `KL-RTL-025` | 停止要求の無条件上書き | [107](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L107) | — | — | [111](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L111) |
| `KL-RTL-026` | リセット時の入力取り込み | [119](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L119) | [121](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L121) | — | [123](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L123) |
| `KL-RTL-027` | 緊急信号の感度リスト漏れ | [127](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L127) | — | — | [128](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L128) |
| `KL-RTL-028` | 全ビット 0 の判定にビット反転を使用 | [130](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L130) | — | — | [131](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L131) |
| `KL-RTL-029` | 高インピーダンス判定に論理等価を使用 | [137](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L137) | — | — | [138](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L138) |
| `KL-RTL-030` | 8 チャネルを 2 ビットで選択 | [143](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L143) | [144](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L144) | — | [145](https://github.com/kurochan001/kirima-lint/blob/4b1b54b3bcb24c0cf95a9277a1cfa5c7528d2c6b/tests/projects/rtl_review.sv#L145) |
| **計** | **38 箇所** | **18** | **4** | **0** | **16** |

### 設計判断と推奨事項

- **クロック関係**　取得用 `adc_clk` とホスト用 `bus_clk` の位相関係は保証されません。`torn` には転送中のデータを保持する仕組みがなく、要対応です。一方、`local_clk` は `adc_clk` の直結別名です。同じ `017` でも `mirror` は例外です。
- **意図した使い方**　`018` の予備コネクタは配線が逆で、交換接続が仕様です。名前指定で意図を明示できます。`026` の起動モードはリセット中も安定した基板設定を読みます。固定値が必要な `busy` とは要件が異なります。`030` の保守用端子は先頭 4 チャネルだけを公開します。これらを根拠に規則全体を無効にすると、同じ回路の要対応箇所も隠れます。
- **初回の見逃し**　バスと有効信号を同じブロックで更新する 39 行目（`017`）と、同期化後の片側をマスクしてから合流する 66 行目（`020`）は、どちらも検出できるようになりました。同一クロックの転送（37 行目）と、1 本の同期化出力とローカル信号の演算（67・68 行目）は指摘なしのままです。
- **残る対象外**　条件付きの取り込み、後の文で上書きされる転送、両側にマスクがある合流、2 段以上のマスク、配線を経た合流は検出しません。これらは設計レビューで確認してください。[017](rules/guide/KL-RTL-017.md) と [020](rules/guide/KL-RTL-020.md) のガイドに条件と意図した例外をまとめています。

独立した自作例による静的評価です。実案件の誤検出率、物理タイミング、CDC の安全性は判定できません。16 規則は引き続き選択式を推奨します。[判定処理](../tools/rtl_review.py)・[回帰試験](../tests/test_rtl_review.py)・[規則ごとの適用条件と規格の参照箇所](rules/README.ja.md#rtl-quality)

## 実験規則の評価

同じコマンドに `--experimental` を追加し、`KL-RTL-012`（同一エッジの転送）、`KL-RTL-013`（非同期リセット）、`KL-RTL-014`（分岐後の代入前読み出し）、`KL-UVM-003`（objection 解放前の return）を有効にしました。各列は `0dca157` での 12 回の中央値と最大常駐メモリです。

| 案件 | 既存 6 検査を選択 | 実験 4 検査も選択 | 追加指摘 |
|---|---|---|---:|
| テンプレート | 0.362 秒・224 MiB | 0.358 秒・224 MiB | 0 |
| DDR | 0.347 秒・213 MiB | 0.329 秒・213 MiB | 0 |

全 48 回で解析完了、既存の警告で `gate: fail`、同一構成内での識別子変化は 0 件でした。測定時の負荷やキャッシュの影響を含みます。実案件で追加指摘がなかったため、適合率は算出できません。見逃しの有無も未確定です。

- 反復測定の後、一時コピーだけに [転送](../tests/cases/transfer.sv)・[リセット](../tests/cases/reset.sv)・[分岐後の読出し](../tests/cases/conditional.sv)・[実 UVM を使う例](../tests/projects/objection.sv)を追加してトップに `bind` します。両案件で各規則が対象の語を 1 回ずつ示しました。転送元をノンブロッキング代入に変更し、リセット代入を補い、分岐の両側で代入し、早期リターン前にも解放すると、追加指摘は各 0 件です。
- [独立した組合せ試験](../tests/test_paths.py)で、転送 64 例中 8 例、リセット 32 例中 16 例、分岐後の読出し 32 例中 8 例、objection 16 例中 8 例を検出しました。検出対象 40 例の見逃しと対照 104 例への余分な指摘はともに 0 件です。既定設定では 144 例すべてに指摘がありません。この試験の正解は[限定した構文と経路](rules/README.ja.md)への該当で、実行時の不具合の有無は判定していません。

## 既知の指摘の照合

再現コマンドに `--policy-control` を付けると、一時領域だけで候補を出力して照合します。日英で候補、入力、指摘位置、識別子、照合結果が一致するか、複数の指摘に対応する候補を採用しないかを検査します。実案件の指摘の承認や除外は行いません。

2026-12-30 に、[宣言名による照合](POLICY.ja.md)の前後（`6877683` と `f6e0a74`）を上記の混在構成で比較しました。各指摘には識別子がありましたが、一つに絞れない場合はすべて新規扱いです。

| 案件 | 全件 | 一意に照合できた指摘 | 複数に該当する指摘 | 変更後の新規の内訳 |
|---|---:|---:|---:|---|
| テンプレート | 2,585 | 2,148 → 2,357 | 437 → 228 | プロジェクト 137、外部 91 |
| DDR | 2,267 | 1,854 → 2,052 | 413 → 215 | プロジェクト 124、外部 91 |

`0dca157` でも両構成で一意に照合できた件数と曖昧なグループ数は変更後の値と一致しました。一意な候補をすべて既知扱いにした試験でも、両案件とも新規警告が残り `gate: fail` です。変更後に複数の指摘が対応した識別子はそれぞれ 75 個と 70 個です。この件数は指摘の正しさや不具合の個数を表しません。

<a name="suite-pitfalls"></a>

## kirimasim-tests での選択式 11 規則の確認

2026-12-31 に Linux で [kirimasim-tests の固定版](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests)を使い、[11 規則](rules/README.ja.md#suite-pitfalls)の追加前（`9cd1bb3`）と追加後を比較しました。上記の 2 案件とは別に、各ファイルを単独で lint した結果です。

`tests/ch7`、`ch9`、`ch11`、`ch16`、`ch18`、`ch19`、`ch20`、`ch40` 直下の `.sv` から `:type: simulation` を含み `:should_fail_because:` を含まないものを選びました。全 2,040 ファイルに `--profile tb`、うち 7 章と 11 章の 936 ファイルに `--profile rtl` も実行しました。各ソースのディレクトリから `--format json` を付け、ファイル名に `class_handle_equality_` がある場合は `-I class_handle_equality` を追加しました。

- **既定の検査**では全 2,976 回で終了値と各指摘の ID、行、重大度、識別子（`fingerprint`）が一致しました。終了値 0 が 2,153 回、1 が 817 回、2 が 6 回でした。
- **解析未完了の 6 回**は、20 章のエラボレーション時の `$error`・`$fatal` が 4 件、9 章の `AlwaysWithoutTimingControl` と `InvalidEventExpression` が各 1 件です。
- **[TB](../examples/tb-pitfalls.toml) と [RTL](../examples/rtl-pitfalls.toml) の設定例**でプロファイル指定を置き換えると、終了値を変えずに 8 ファイルで新しい ID の指摘が計 11 件ありました。`KL-RTL-031` が 4 件、`KL-RTL-032` が 1 件、`KL-TB-012` が 3 件、`KL-RAND-003` が 2 件、`KL-RAND-004` が 1 件です。既存の警告との統合や意図的な記述も含むため、検出数から不具合数は判断できません。

次の 5 ファイルは、修正前の版も使って対象の規則ごとに比較しました。数値は各 ID の件数で、ほかの警告は含みません。`assert final` の成功時と失敗時の呼び出しは同じ行にあります。

| Issue | 規則 | 修正前の該当行 | 固定版 | 件数の変化 |
|---|---|---|---|---|
| [#45](https://github.com/kurochan001/kirimasim-tests/issues/45) | `KL-COV-002` | [test_cg_transition_syntax_all_forms.sv](https://github.com/kurochan001/kirimasim-tests/blob/c9b2b5af7866ca2a9fdef9a60561b6ddaf09a0ce/tests/ch19/test_cg_transition_syntax_all_forms.sv#L31) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch19/test_cg_transition_syntax_all_forms.sv) | 1 → 0 |
| [#120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` | [test_process_random_state.sv](https://github.com/kurochan001/kirimasim-tests/blob/240091193208c0bbe5d44ea88bb5fd129d061d12/tests/ch9/test_process_random_state.sv#L32) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_process_random_state.sv) | 1 → 0 |
| [#120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` | [test_process_self_status_kill.sv](https://github.com/kurochan001/kirimasim-tests/blob/240091193208c0bbe5d44ea88bb5fd129d061d12/tests/ch9/test_process_self_status_kill.sv#L34) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_process_self_status_kill.sv) | 1 → 0 |
| [#165](https://github.com/kurochan001/kirimasim-tests/issues/165) | `KL-SVA-004` | [test_deferred_assertion_flush.sv](https://github.com/kurochan001/kirimasim-tests/blob/6a8100fdf499f8b5441535460c67f4edb0ff0054/tests/ch16/test_deferred_assertion_flush.sv#L58) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch16/test_deferred_assertion_flush.sv) | 2 → 0 |
| [#176](https://github.com/kurochan001/kirimasim-tests/issues/176) | `KL-COV-003` | [test_coverage_save_merge.sv](https://github.com/kurochan001/kirimasim-tests/blob/6a8100fdf499f8b5441535460c67f4edb0ff0054/tests/ch40/test_coverage_save_merge.sv#L42) | [0544588](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch40/test_coverage_save_merge.sv) | 1 → 0 |

<a name="uvm-contracts"></a>

## kirimasim-uvm-tests から得た 7 規則の評価

### 夜間実行の結果と規則の選び方

[2026-12-31 の Nightly](https://github.com/kurochan001/kirimasim-uvm-tests/actions/runs/52853362310) から、kirimasim 0.7.5（`6a1240968549`）で同一の [2,829 件](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a1cd91d58c28a294c1d915afba10342993de9413/tests)を測定した [Accellera UVM 2020.3.2](https://github.com/kurochan001/kirimasim-uvm-tests/blob/4cd1bae742f2bff259d9475be61ac3ba2f4531a9/latest/kirimasim.json) と [Kirima UVM 修正版](https://github.com/kurochan001/kirimasim-uvm-tests/blob/4cd1bae742f2bff259d9475be61ac3ba2f4531a9/latest/kirimasim@2020.3.2-kirima-1-fix.json) の結果をテスト名で照合しました。前者の一致 2,376 件は後者でも一致し、不一致 392 件のうち 336 件が一致に変わりました。両方で不一致が 56 件、未対応が 61 件です。ここでは公開済みのシミュレーション結果を参照し、ローカルでは静的解析を行いました。

不正な呼び出しでエラーを期待するテストは、期待どおり拒否されると合格します。たとえば [操作フラグを二つ渡すテスト](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u05/test_field_op_rejects_combined_pack_unpack_flags.sv#L39) は公式版で不一致、修正版で一致ですが、どちらの入力にも同じ呼び出しがあります。[選択式の規則](rules/README.ja.md#uvm-contracts)はこの呼び出しと、[ライブラリ側の条件式](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/docs/uvm-findings.ja.md)を別々に調べます。

### ローカルの静的解析

2,829 件をソース検索し、関連する API 名やキーを含む 293 件を両ライブラリで解析しました。各列は規則 ID、ファイル、行、列で重複を取り除いた位置の数です。ライブラリ側の同じ位置は何度読み込んでも 1 件とします。

| 規則 | 公式版 | 修正版 | 代表例 |
|---|---:|---:|---|
| `KL-UVM-004` | 2 | 2 | [パックとアンパックの同時指定](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u05/test_field_op_rejects_combined_pack_unpack_flags.sv#L39) |
| `KL-UVM-005` | 3 | 3 | [64 ビットの入力に 65 を指定](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u16/test_packer_integral_size_65_reports_error_before_independent_boundary_control.sv#L60) |
| `KL-UVM-006` | 4 | 4 | [null のアイテム](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u14/test_sequence_start_item_null_argument_reports_error_and_returns.sv#L64) |
| `KL-UVM-007` | 2 | 2 | [通常のオブジェクト型を既定のシーケンスに指定](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u15/test_default_sequence_rejects_object_wrapper_with_required_error.sv#L94) |
| `KL-UVM-008` | 6 | 6 | [終端ターゲットからの接続](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/u12/test_tlm2_blocking_target_socket_connect_reports_error_for_each_forbidden_call.sv#L53) |
| `KL-UVM-009` | 1 | 0 | [仮想クラスを直接生成](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uE/test_builtin_dispatcher_virtual_class_rejects_direct_construction.sv#L31) |
| `KL-TB-013` | 1 | 0 | `uvm_field_op.svh:73` · `flag_check & !$onehot(flag_check)` |

- 公式版はテスト 15 ファイルの 18 箇所とライブラリの 1 箇所、修正版はテスト 14 ファイルの 17 箇所を指摘しました。公式版の 15 ファイルのうち 11 件は Nightly で不一致から一致に変わり、3 件は両方で一致、1 件は両方で不一致でした。規則による指摘数をそのまま不具合数には換算できません。
- 各ライブラリで解析完了は 292 件です。公式版は [列挙型の復元マクロ](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uB/test_unpack_macro_enum_interoperates_with_an_independent_scalar_api.sv) が `slang/NotEnoughMacroArgs` で解析未完了です。修正版は直接生成を拒否する負例が `slang/NewVirtualClass` となり、`KL-UVM-009` を重ねません。
- [97 ビットのパック](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/tests/uB/test_pack_macro_intn_97_interoperates_with_an_independent_scalar_api.sv#L38)など 4 件では、マクロの 64 ビット経路が定数条件で選択されません。両ライブラリでその経路に `KL-UVM-005` が出ないことを確認しました。
- 別に代表 21 件を両方で 1 ファイルずつ実行し、既定の `--profile tb` で追加前（`fa5c290`）と追加後を比較しました。42 回とも終了値と各指摘の ID、ファイル、行、重大度、識別子が一致しました。元からある警告や期待する拒否を含む比較です。

### 再現方法

[テストの固定版](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a1cd91d58c28a294c1d915afba10342993de9413)を隣のディレクトリに配置し、[配布物の取得方法](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a1cd91d58c28a294c1d915afba10342993de9413/docs/testing.ja.md)に従って `third_party/uvm.lock` と `third_party/kirima-uvm-fix.lock` の両ライブラリを準備します。ビルド後、kirima-lint のルートで次を実行します。

```sh
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --jobs 4 > uvm-evaluation.json
```

[再現スクリプト](../tools/evaluate_uvm.py)はローカルのファイルだけを使います。`:files:` に記載された依存ファイルを先に渡し、[設定例](../examples/uvm-contracts.toml)と `UVM_NO_DPI` を使います。修正版では `KIRIMA_UVM_FIX_ALL` を追加します。通常は 24 件単位で解析し、未完了の組は分割します。各テストを独立に解析する場合は `--batch-size 1` を指定します。

<a name="sva-formal"></a>

## kirimasim-formal-tests から得た SVA の 8 規則

2026 年 12 月 31 日に Linux で [公開スイートの固定版](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/README.ja.md)から 211 入力を作り、[8 規則](rules/README.ja.md#sva-formal)を測定しました。今回実行したのは lint とスイートの Python 参照モデルです。フォーマル検証の結果は [12 月 30 日の CI](https://github.com/kurochan001/kirimasim-formal-tests/actions/runs/52661721217) と下記の公開記録に基づきます。

### 前提で検査が成立しない場合

[FIFO とバスの到達性の検証記録](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/docs/vacuity.ja.md)では、通常時の 5 構成で前件 48 件のうち 47 件とカバー 40 件が到達可能です。同じ構成でリセットを保持すると、リセット用の 5 前件だけが成立し得ます。

| 条件 | 今回の lint 結果 | 読み方 |
|---|---|---|
| 通常時 5 構成 | 8 規則の指摘なし | 深さ 1 の FIFO の `ap_shift` は 2 個目のデータを必要とします。前件の未到達を知るには状態の解析が必要です。 |
| `HOLD_RESET` あり 5 構成 | `005` は未到達の前件 43/43 件、`006` は未到達のカバー 33/40 件 | `cp_flush` 2 件、`cp_reset_half` と `cp_reset_both` 各 2 件、`cp_reset_two` 1 件は状態に依存するため対象外です。 |
| [IRQ の 5 構成](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/rtl/irq.sv) | 通常と優先順位のバグ版は 0 件。`irq_masked` は `cp_both`、`irq_locked` は前件 3 件と `cp_both`、`irq_conflict` は `ap_reset` と `as_initial_reset` | `007` の初回の矛盾は `at_start` が初期値を保つ場合に限ります。優先順位のバグそのものは検出しません。 |

### サンプル時点と無効化

[49 種類の式](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/docs/properties.ja.md)に無効化の有無と波形 2 種類を組み合わせた 196 設計を調べました。各設計は 4 系統のアサーションとカバーを持ちます。2 バックエンドでの公開結果は判定 392 件、証拠波形 2,152 件、再生比較 196 組です。

| 規則 | 指摘した設計とラベルの組数 | 主な対象 |
|---|---:|---|
| `KL-SVA-008` | 16 | 非重複含意と追加の遅延 |
| `KL-SVA-009` | 48 | 範囲を持つ前件、上限なしの遅延、反復 |
| `KL-SVA-010` | 16 | 次のサンプルで前件終端の値を参照 |
| `KL-SVA-011` | 16 | 終端の異なるシーケンスの `and` |
| `KL-SVA-012` | 96 | [フォーク `38d1670`、svlang `6c25f24`](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/versions.json) で後からの無効化を照合する箇所 |

[参照モデルの比較](https://github.com/kurochan001/kirimasim-formal-tests/blob/14987a167941d1b66811197118e42b8b0d68e666/disable_check.py)では、42 設計でラベルごとの最初の観測に計 133 件の差がありました。内訳は報告の遅れ 93 件、探索深さを超えたもの 30 件、判定後の無効化による消失 10 件です。`012` の 96 箇所に、最後の 10 件（違反 7 件、カバー成立 3 件）がすべて含まれました。96 件の不具合が見つかったという意味ではありません。波形だけを変えた 98 組で、指摘した ID とラベルはすべて一致しました。`009` と `012` は同じ式を別の理由で指摘できます。

### 再現方法

ビルド済みの kirima-lint のルートから実行します。[評価スクリプト](../tools/evaluate_sva.py)は対象リポジトリの Python コードを読み込むため、信頼できるチェックアウトを使ってください。通常の lint と回帰試験に外部スイートは不要です。

```sh
git clone https://github.com/kurochan001/kirimasim-formal-tests.git ../kirimasim-formal-tests
git -C ../kirimasim-formal-tests checkout --detach 14987a167941d1b66811197118e42b8b0d68e666
python3 tools/evaluate_sva.py ../kirimasim-formal-tests --binary build/kirima-lint
```

変更前の実行ファイルを `--previous /path/to/kirima-lint` で指定すると、`--profile tb` の終了値と JSON の `findings` も比較します。変更前 [`18436ae`](https://github.com/kurochan001/kirima-lint/commit/18436aea2f84b2bbafdcae30ef3d066c6c26e156) と今回の結果は 211 入力すべてで一致しました。

<a name="unr-coverage"></a>

## kirimasim-unr から得たカバレッジの 9 規則

2026 年 12 月 31 日に Linux で [kirimasim-unr の固定版](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/README.ja.md)の全 33 個の SystemVerilog ファイルに [9 規則](rules/README.ja.md#unr-coverage)を適用しました。今回実行したのは lint です。シミュレーション、到達例、証明の結果はリンク先の公開記録を参照しました。

設計単体 20 構成とテストベンチを組み合わせた 19 構成で、それぞれ [RTL 用](../examples/rtl-unr.toml)と [TB 用](../examples/tb-unr.toml)を実行しました。全 78 条件で解析が完了し、助言は延べ 47 件です。規則 ID・ファイル・行・列が同じ指摘をまとめると 22 箇所です。この数は検出したバグ数や到達不能の証明数には換算できません。

| 規則 | 箇所 | 照合した例 |
|---|---:|---|
| `KL-RTL-033` | 5 | [X/Z の影響を調べた 4 例](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u2b/README.md)と [command_unit](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-l1/command_unit.sv) の `default`。前者では 2 値モデルで未到達でも 4 値実行で `c_flag` が成立します。 |
| `KL-RTL-034` | 1 | [ring](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-u4/ring.sv) の `q == 2` の項目で `q[0]` は 0 です。2 → 1 の直接遷移を選ぶ真側は通りません。 |
| `KL-RTL-035` | 2 | [fsm_seen](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-u3/README.md) の `seen10_fall` と `seen11_fall`。`seen11_rise` の未達には別途、状態の解析が必要です。 |
| `KL-RTL-036` | 1 | [C02](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u4a/c02/toggles.sv) の `pulse` です。同じ実行で回数が 0 だった `r` は X から 1 への変化で、検出条件が異なります。 |
| `KL-RTL-037` | 2 | [C01](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/tests/fixtures/u3a/c01/c01.sv) の `st == 3` と ring の状態 3 の項目です。両方とも初期値と全代入先は 0、1、2 に限られます。 |
| `KL-RTL-038` | 1 | [カウンター](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/user-guide.ja.md)の `c > 9`。`c == 9` の真側は 6 回の実行で未達でも 20 回では成立し、今回の対象外です。 |
| `KL-COV-004` | 1 | ring の `cp_arc_21` は遷移元の値とビット条件が矛盾します。`cp_arc_20` は対象外です。 |
| `KL-COV-005` | 2 | [L1](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/example-l1/README.md) の `cu_line_l26_default` と `cu_fsm_arc_default_idle` が 2 ビットの全符号を除外します。 |
| `KL-COV-006` | 7 | command_unit の 4 箇所、guarded_unit の制約付き 2 版で各 1 箇所、ring の `cp_rhs_true` と `cp_arc_12` の組です。 |

[12 月 30 日の測定比較](https://github.com/kurochan001/kirimasim-unr/blob/d95fb60fd18ae2ff03676f9306e84eb4b640ac60/docs/notes/check-cov-2026-12-30.ja.md)では、ring の `cp_arc_21` と `cp_state_3` は有界探索だけでは未決着で、別に証明書を検査しています。lint は前者の cover の矛盾と後者の RTL 側の代入先を指摘します。式の評価と FSM の遷移が同じ入力で起こっても、それぞれが測定する対象は異なります。`006` は測定点の対応を確認するための助言です。結果の転記や除外は行いません。

### カバレッジ規則の測定を再現する

ビルド後に kirima-lint のルートから次を実行します。[評価スクリプト](../tools/evaluate_unr.py)はローカルのソースを読み、外部のシミュレータや検証器を起動しません。

```sh
git clone https://github.com/kurochan001/kirimasim-unr.git ../kirimasim-unr
git -C ../kirimasim-unr checkout --detach d95fb60fd18ae2ff03676f9306e84eb4b640ac60
python3 tools/evaluate_unr.py ../kirimasim-unr --binary build/kirima-lint
```

`--previous /path/to/kirima-lint` を追加すると、同じ既定設定で新旧の終了値と JSON の `findings` を比較します。[変更前の `2570e47`](https://github.com/kurochan001/kirima-lint/commit/2570e47be8a577f4d105b96cb49b11099a6a962a) と全 78 条件で一致しました。規則の有効化前後も終了値と既存診断を比較しました。この比較だけは、設定に依存する `fingerprint` を除いています。

<a name="ddr"></a>

## DDR の変異試験から得た 10 規則

[規則の検出条件](rules/README.ja.md#ddr) · [評価スクリプト](../tools/evaluate_ddr.py) · [対象版 7ebb1c9](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/7ebb1c962f49276fe19670221043f298e0581467)

**元の設計に対する追加指摘は 0 件です。** 検査漏れを調べるための変異を 1 件ずつ加えると、SystemVerilog の 239 件中 21 件で新規規則が反応しました。22 か所すべてがパッチ適用後の変更行にあります。最終ビートのマスクを変えるパッチでは 1 行の 2 式が該当します。C のドライバーを変える 3 件は対象外です。

ここで数えたのは新規 10 規則の指摘です。元の設計の不具合数や、シミュレーションで検出できる変異の割合は表していません。例えば `bank_trcd_early` のようなコマンド間隔の誤りは、実際の発行タイミングを検証する必要があります。[kirimasim 0.7.5 で 107 本が合格した記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/kirimasim-0.7.5.ja.md)を参照しました。今回実行したのは静的検査です。

| 規則 | 変異数 | 指摘箇所 | 該当パッチ |
|---|---:|---:|---|
| [`KL-RTL-039`](rules/guide/KL-RTL-039.md) | 1 | 1 | [`sched_row_top_bit`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/sched_row_top_bit.patch) |
| [`KL-RTL-040`](rules/guide/KL-RTL-040.md) | 1 | 1 | [`map_bits_swapped`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/map_bits_swapped.patch) |
| [`KL-RTL-041`](rules/guide/KL-RTL-041.md) | 2 | 2 | [`regs_clear_wins`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/regs_clear_wins.patch), [`regs_idle_clear_wins`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/regs_idle_clear_wins.patch) |
| [`KL-RTL-042`](rules/guide/KL-RTL-042.md) | 3 | 3 | [`stats_clear_partial`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_clear_partial.patch), [`stats_count_beats_clear`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_count_beats_clear.patch), [`stats_reset_one`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/stats_reset_one.patch) |
| [`KL-RTL-043`](rules/guide/KL-RTL-043.md) | 1 | 1 | [`axi_wready_early`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/axi_wready_early.patch) |
| [`KL-RTL-044`](rules/guide/KL-RTL-044.md) | 1 | 2 | [`axi_last_mask_lost`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/axi_last_mask_lost.patch) |
| [`KL-TB-014`](rules/guide/KL-TB-014.md) | 3 | 3 | [`dfi_mon_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dfi_mon_real_time.patch), [`phy_time_from_ns`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/phy_time_from_ns.patch), [`pin_mon_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/pin_mon_real_time.patch) |
| [`KL-TB-015`](rules/guide/KL-TB-015.md) | 1 | 1 | [`dram_time_from_ns`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dram_time_from_ns.patch) |
| [`KL-TB-016`](rules/guide/KL-TB-016.md) | 1 | 1 | [`phy_real_time`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/phy_real_time.patch) |
| [`KL-TB-017`](rules/guide/KL-TB-017.md) | 7 | 7 | [`ddr_rules_paying_refresh`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_paying_refresh.patch), [`ddr_rules_reset_pulse`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_reset_pulse.patch), [`ddr_rules_retired_never`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/ddr_rules_retired_never.patch), [`dfi_mon_no_width`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/dfi_mon_no_width.patch), [`pin_mon_reset_edge`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/pin_mon_reset_edge.patch), [`scb_pass_open`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/scb_pass_open.patch), [`sw_interval_rounded`](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/mutants/sw_interval_rounded.patch) |

### 設計仕様と照合する例

- [D6 の計画バグ](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d6.ja.md)のうち、行番号の最上位の比較漏れとアドレス 2 ビットの交換は MAP-01、最終ビートのマスク消失は AXI-03 に対応します。[設計仕様 2.3#7、#11](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L121-L125)では全バイト無効も許され、対応するアドレスの受理前は WREADY を 0 にします。この待機条件はこの DUT 固有です。
- [D5 の記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d5-bench.ja.md)では `regs_clear_wins` を `t_irq` と `t_events` が見逃しました。`t_refused` と `t_random` では、タイミングの重なりによって見つかった例が報告されています。[4.1#7](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L187) では同時発生時にイベントを残します。一方、[5.10#9](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/vplan/spec.txt#L453) ではカウンタのクリアが同時加算に優先します。同じ優先順位にそろえると片方の仕様を満たせません。
- [D4 のモデル](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d4-model.ja.md)と[モニターの検証](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/notes/d4-rules.ja.md)には、時刻を実数の ns で扱うと長時間実行で差が出る例があります。下の倍精度計算では、整数に戻す前に 0.5 ps のずれが生じ、別の例では 1 ps 差の時刻を区別できなくなります。

```python
t = 4500000000000021
assert t / 1000.0 * 1000.0 - t == 0.5
assert 9000000000000001 / 1000.0 == 9000000000000002 / 1000.0
```

### DDR の再現手順

Python 3.12 と Git を使い、ビルド後のリポジトリ直下で実行します。チェックアウトは既存の作業と重ならない場所に用意してください。

```sh
git clone https://github.com/kurochan001/kirimasim-uvm-ddr.git ../kirimasim-uvm-ddr
git -C ../kirimasim-uvm-ddr checkout --detach 7ebb1c962f49276fe19670221043f298e0581467
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py)
python3 tools/evaluate_ddr.py --binary build/kirima-lint --jobs 4 \
  --ddr ../kirimasim-uvm-ddr \
  --uvm ../kirimasim-uvm-tests/third_party/uvm/2020.3.2/src
```

一時ディレクトリに [RTL 構成](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/docs/strategy/blocks.toml)と [TB 構成](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/7ebb1c962f49276fe19670221043f298e0581467/tb/sim.toml)を展開し、`mixed`、`tb_ddr_mc`、`1ns/1ps` で解析します。インクルード先を含め RTL 14、TB 77、外部 UVM 170 ファイルです。`--only sched_row_top_bit` のように拡張子を除いた名前を繰り返し指定できます。`sites` にはパッチ適用後のファイル名、行、列、実際の変更行との一致を記録します。

`--previous /path/to/kirima-lint` は元の設計で既定の診断を比較します。[96a67ba](https://github.com/kurochan001/kirima-lint/commit/96a67ba8b0b7f1d49d6a0786474dd2d1cb6503aa) と終了値 1、プロジェクト 1,105 件、外部 1,147 件の診断が一致しました。旧版単独の反復でも型の特殊化に差が出た外部 UVM の `slang/dynamic-cast-const` に限り、`originalDiagnostics` を比較から外しました。位置、重大度、`fingerprint` は比較しています。

<a name="template"></a>

## UVM テンプレートの検証から得た 9 規則

[規則の検出条件](rules/README.ja.md#template) · [評価スクリプト](../tools/evaluate_template.py) · [対象版 55ec4bf](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820)

**元の設計の 5 構成すべてで、新しい指摘は APB の `default` ビン 1 か所だけでした。** RTL の変異を個別に適用すると、新規 6 規則で 6 件の変異を検出しました。既存の `KL-RTL-041` と対象を広げた `KL-RTL-042` を合わせると 40 件中 8 件、9 か所です。元からあるビンの助言を除いた 9 か所すべてが実際の変更行にあります。

### テストで見逃した条件

- [M2 の初回試験](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m2-trials.ja.md#L36-L56)では、全ベースアドレスが 64 KiB の倍数で、オフセットの加算を OR に変えた変異を見逃しました。ベースを 1 エントリずらすと違いが現れます。`KL-RTL-046` は入力値を与える前に、両方が同じビットを使う式を示します。
- [M8 の記録](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m8-regression.ja.md#L93-L103)では、統計カウンタの上位ビットが PRDATA まで届くことを確かめる `t_stat_wrap` を追加し、30 シードで合格しています。`KL-RTL-048` と `049` はこの経路で情報を落とす 2 種類の変異を検出します。[レジスタ仕様](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/vplan/spec.txt#L181-L183)ではいずれの値も 32 ビットです。

### 2 キュー構成の RTL 変異試験

| 規則 | 変異パッチ | 適用後のファイル | 行:列 | 今回の変更 |
|---|---|---|---|---|
| [`KL-RTL-041`](rules/guide/KL-RTL-041.md) | [`regs_write_wins`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_write_wins.patch) | `rtl/regs/cmd_dma_regs.sv` | `282:11` | 既存 |
| [`KL-RTL-042`](rules/guide/KL-RTL-042.md) | [`top_stat_clear_counts`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_stat_clear_counts.patch) | `rtl/cmd_dma_stat.sv` | `26:19` | 拡張 |
| [`KL-RTL-045`](rules/guide/KL-RTL-045.md) | [`wr_full_strobe`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/wr_full_strobe.patch) | `rtl/cmd_dma_wr.sv` | `119:24` | 新規 |
| [`KL-RTL-046`](rules/guide/KL-RTL-046.md) | [`fetch_address_or`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/fetch_address_or.patch) | `rtl/cmd_dma_fetch.sv` | `63:47` | 新規 |
| [`KL-RTL-047`](rules/guide/KL-RTL-047.md) | [`top_end_of_memory`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_end_of_memory.patch) | `rtl/cmd_dma_check.sv` | `28:47, 28:94` | 新規 |
| [`KL-RTL-048`](rules/guide/KL-RTL-048.md) | [`regs_stat_cpl_cut`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_stat_cpl_cut.patch) | `rtl/regs/cmd_dma_regs.sv` | `237:57` | 新規 |
| [`KL-RTL-049`](rules/guide/KL-RTL-049.md) | [`top_stat_cycles_cut`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/top_stat_cycles_cut.patch) | `rtl/cmd_dma_top.sv` | `100:88` | 新規 |
| [`KL-RTL-050`](rules/guide/KL-RTL-050.md) | [`regs_clear_all`](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/mutants/regs_clear_all.patch) | `rtl/regs/cmd_dma_regs.sv` | `283:43` | 新規 |

`top_end_of_memory` は送信元と送信先を同じ行で比較します。[仕様 5.4.3#6](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/vplan/spec.txt#L288)に照らし、最終バイトが範囲内かを両方で確認します。`KL-RTL-042` は `if (enable) count <= count + 1;` のような更新も扱います。`KL-RTL-041` と `042` は比較用に追加で指定しており、[RTL 設定例](../examples/rtl-template.toml)には新規 6 規則だけが入っています。

[M8 の動的な変異試験](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m8-regression.ja.md#L95-L103)では 40 件すべてを検出しています。今回の静的検査で残った 32 件には順序や待ち時間を変える例があります。この結果から機能検証の合否は判断できません。

### カバレッジと DPI-C

- `KL-COV-007` は [cp_strb の others](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/tb/agents/apb/apb_coverage.svh#L14-L17) を示します。[Issue #8](https://github.com/kurochan001/kirimasim-uvm-template/issues/8) は smoke の達成数 411 に対し、分母を 721 から 720 に直す必要を報告しています。このビンを観測用に残し、集計側で扱いを確認します。`KL-COV-008` は同じ Issue にある重み 0 の項目用です。対象版に該当箇所がないため、通常のカバーポイントとクロスの[小さな例](../tests/test_template_coverage.py)で検証しました。
- [G1 の 3 例](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/m0-probes/dpi_arrays)では `KL-TB-018` が `gap_slice.sv` の 8 行だけで反応しました。動的配列とキューを丸ごと渡す例は 0 件です。この検査は[固定版 0.7.4](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/docs/notes/kirimasim-0.7.4.ja.md)を対象とします。64 ビットを超える乱数変数などの G25 は[本体で対応済みとの報告](https://github.com/kurochan001/kirimasim/issues/349#issuecomment-8237951529)があるため、一般規則には含めていません。

### テンプレートの測定を再現する

Python 3.12 と Git を使います。入力には新しい作業ディレクトリを使い、kirima-lint のビルド後にリポジトリ直下で実行します。

```sh
git clone https://github.com/kurochan001/kirimasim-uvm-template.git ../kirimasim-uvm-template
git -C ../kirimasim-uvm-template checkout --detach 55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py)
python3 tools/evaluate_template.py --binary build/kirima-lint --jobs 4 \
  --template ../kirimasim-uvm-template \
  --uvm ../kirimasim-uvm-tests/third_party/uvm/2020.3.2/src
```

[ビルド構成](https://github.com/kurochan001/kirimasim-uvm-template/blob/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820/tb/sim.toml)から `cmd_dma`（2 キュー）、1・3・4 キュー、DUT の既定値を使う構成を選び、`mixed`、`tb_top`、`1ns/1ps` で解析しました。各構成とも RTL 15、TB 60、外部 UVM 170 ファイルです。パッチは一時ディレクトリで 1 件ずつ適用し、解析後に元に戻します。今回シミュレーションやフォーマル検証は再実行していません。

`--previous /path/to/kirima-lint` を付けると 5 構成で既定の診断を比較できます。[8d6db5f](https://github.com/kurochan001/kirima-lint/commit/8d6db5f8da6b01d531a7d3fecfdee2312e2562e1) と各構成で終了値 1、プロジェクト 1,438 件、外部 1,147 件の診断が一致しました。[DDR の比較](#ddr)と同じく、外部 `slang/dynamic-cast-const` の付加情報 `originalDiagnostics` だけを比較から除いています。

<a name="kirima-uvm"></a>

## Kirima UVM の検証結果から得た 12 規則

[規則と根拠](rules/README.ja.md#kirima-uvm) · [設定例](../examples/tb-kirima-uvm.toml) · [評価スクリプト](../tools/evaluate_uvm.py)

**元のシミュレーション結果**　[kirima-uvm の記録](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/docs/fix-build.ja.md)では、2026-12-25 に kirimasim 0.7.0、macOS arm64、`UVM_NO_DPI` で 2,829 本を実行し、期待値と一致したのは Accellera 版が 2,314 本、修正版が 2,620 本でした。各修正の検証記録を読み、呼び出し側で値や順序を確認できるものを選びました。例えば、[簡易パターン](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-plus.ja.md)の `a+b` と `aXb` が一致するかどうかはライブラリによって変わります。

**今回の静的解析**　両ライブラリで、[kirima-uvm の検証例](https://github.com/kurochan001/kirima-uvm/tree/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks)から 11 ファイル 31 か所、[kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/tests)から 22 ファイル 31 か所に助言が出ました。規則と位置は両版で同じです。12 規則すべてについて少なくとも 1 か所を実際のコードで確認しました。元のシミュレーションは再実行していません。

| 入力 | Accellera 2020.3.2 で解析完了 | [Kirima v2020.3.2-1](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/third_party/kirima-uvm-fix.lock) 修正モードで解析完了 |
|---|---:|---:|
| `checks/*.sv`、検証例ごとの切り替えなし | 84 / 95 | 95 / 95 |
| 上の未完了分で公式版向けの分岐を指定 | 9 / 9、追加の指摘 0 | 対象外 |
| 2,829 本から関連する名前を含む候補を抽出 | 311 / 311 | 311 / 311 |

公式版では計 93 本が解析できました。残る [core_service_controls.sv](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/core_service_controls.sv) と [printed_names_controls.sv](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/printed_names_controls.sv) は公式版で拒否されることを明記した例です。未完了は無指摘として扱いません。

| 規則 | 検証例の箇所数 | 311 本の箇所数 | 指摘の例 |
|---|---:|---:|---|
| [`KL-UVM-010`](rules/guide/KL-UVM-010.md) | 12 | 1 | [`config_field_controls.sv:34`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/config_field_controls.sv#L34) |
| [`KL-UVM-011`](rules/guide/KL-UVM-011.md) | 2 | 2 | [`glob_literal_controls.sv:47`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob_literal_controls.sv#L47) |
| [`KL-UVM-012`](rules/guide/KL-UVM-012.md) | 0 | 8 | [`test_is_match_plus_requires_at_least_one_character.sv:32`](https://github.com/kurochan001/kirimasim-uvm-tests/blob/a9b38f1cc50f154e2e81556649047c0cbcd8f90a/tests/uF/test_is_match_plus_requires_at_least_one_character.sv#L32) |
| [`KL-UVM-013`](rules/guide/KL-UVM-013.md) | 1 | 13 | [`base_policy_controls.sv:150`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/base_policy_controls.sv#L150) |
| [`KL-UVM-014`](rules/guide/KL-UVM-014.md) | 1 | 3 | [`response_queue_controls.sv:76`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response_queue_controls.sv#L76) |
| [`KL-UVM-015`](rules/guide/KL-UVM-015.md) | 1 | 1 | [`response_queue_controls.sv:93`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response_queue_controls.sv#L93) |
| [`KL-UVM-016`](rules/guide/KL-UVM-016.md) | 2 | 0 | [`frontdoor_clear_controls.sv:70`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/frontdoor_clear_controls.sv#L70) |
| [`KL-UVM-017`](rules/guide/KL-UVM-017.md) | 2 | 0 | [`endian_controls.sv:72`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/endian_controls.sv#L72) |
| [`KL-UVM-018`](rules/guide/KL-UVM-018.md) | 2 | 0 | [`ral_bus_controls.sv:35`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/ral_bus_controls.sv#L35) |
| [`KL-UVM-019`](rules/guide/KL-UVM-019.md) | 1 | 1 | [`ral_item_controls.sv:55`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/ral_item_controls.sv#L55) |
| [`KL-UVM-020`](rules/guide/KL-UVM-020.md) | 6 | 2 | [`queue_empty_controls.sv:37`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/queue_empty_controls.sv#L37) |
| [`KL-UVM-021`](rules/guide/KL-UVM-021.md) | 1 | 0 | [`tr_state_controls.sv:118`](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/tr_state_controls.sv#L118) |

`012` の[検証例](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/base_event_controls.sv#L113-L118)はループの変数を渡すため、定数限定の検査では指摘しません。表の試験集の例は同じ条件を直接書いています。試験集のうち 8 ファイル 12 か所は[過去の失敗一覧](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/docs/failures.csv)の 6 グループ（L036、L040、L041、L098、L136、L157）とファイル名が一致しました。境界を意図的に試すコードを含むため、指摘数はバグ数や失敗原因の特定数を表しません。

### 再現方法

ビルド後、隣に 2 つの新規作業ディレクトリを作れる場所で実行します。`--kirima-uvm` を省くと[従来の 7 規則の評価](#uvm-contracts)に戻ります。

```sh
git clone https://github.com/kurochan001/kirima-uvm.git ../kirima-uvm
git -C ../kirima-uvm checkout --detach 9c4ed797e6c548fa7c8fb445095e44477062c0c8
git clone https://github.com/kurochan001/kirimasim-uvm-tests.git ../kirimasim-uvm-tests
git -C ../kirimasim-uvm-tests checkout --detach a9b38f1cc50f154e2e81556649047c0cbcd8f90a
(cd ../kirimasim-uvm-tests && python3 tools/fetch_uvm.py &&
  python3 tools/fetch_uvm.py --lock third_party/kirima-uvm-fix.lock)
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --kirima-uvm ../kirima-uvm \
  --binary build/kirima-lint --jobs 5 > kirima-uvm-evaluation.json
```

両版に `UVM_NO_DPI`、修正版だけに `KIRIMA_UVM_FIX_ALL` を指定します。試験集での文字列検索は候補選びに限ります。コメントを含み、マクロ展開後に現れる名前などを見落とし得ます。24 本ずつ解析し、未完了の組を分割します。`controls` と `suite` には規則・スコープ・パス・行・列で重複を除いた箇所を記録し、`officialVariants` に再試行のマクロと結果を分けて保存します。

[既存の 2,040 ファイル・2,976 構成](#suite-pitfalls)でも、[変更前](https://github.com/kurochan001/kirima-lint/tree/47733f3f7b5aab0840350ccb3a5a478e37955272)と既定および従来の `*-pitfalls.toml` 設定を比較しました。終了値、規則 ID、行、重大度、`fingerprint` はすべて一致し、既定での未完了 6 構成も変わりませんでした。

<a name="series-verification"></a>

## kirimasim シリーズ 6 リポジトリから得た 11 規則

[規則ごとの着想元、検出条件と図解](rules/README.ja.md#series-verification) · [再現スクリプト](../tools/evaluate_series.py)

2026-12-31 に Linux で SystemVerilog のソースを静的に検査しました。表の数値は対象の規則 ID に限った指摘件数です。対照例のうち W2 は実際の修正前後を使用し、ほかは検証例の抜粋や、その一部を変えたコードを含みます。CPU、シミュレータ、フォーマルエンジンや AMS 連携は実行していません。

| 出典 | 規則 | 比較した記述と件数 |
|---|---|---|
| [kirimasim-bench の W2 修正](https://github.com/kurochan001/kirimasim-bench/commit/048abfd43ec572791c135497813d77bb7af35802) | `KL-RTL-052` | `workloads/w2/tb.sv` の命令側とデータ側の許可信号で修正前 2 件（57 行、63 行）、修正後 0 件。`ibex_core` はパラメータとポートだけを宣言しました。 |
| kirimasim-formal-native | `KL-RTL-051` | 比較結果が `y[0]` を駆動する式で `y[2:0]` を読むと 1 件、`y[3:1]` では 0 件。 |
| kirimasim-formal-native | `KL-SVA-014`、`015` | `[0:1]` のベクトルに対する `$rose` と `$fell` で計 2 件。子への `request` 直結で 1 件、`request && full` で 0 件。 |
| kirimasim-formal | `KL-SVA-016` | カウンタの前提と検査がともに `cnt < 3` で 1 件。検査だけ `cnt < 2` にすると 0 件。 |
| kirimasim-regress | `KL-TB-019` | `REGFILE` の取得に失敗したら停止する原例は 0 件。戻り値を捨てて読み込むと 1 件。 |
| kirimasim-ams | `KL-AMS-001` | `ambiguous.sv` で 1 件。片方を `auxSense` に改名すると 0 件。 |

**追加の確認**　上の 13 入力とは別に、本体の [#432](https://github.com/kurochan001/kirimasim/issues/432) はガード付きメソッド呼び出しで `KL-COV-009` が 0 件、コピー直後の `b.cg.sample()` で 1 件になりました。[#467](https://github.com/kurochan001/kirimasim/issues/467) は定数代入を生成前に移すと `KL-COV-010` が 1 件から 0 件になりました。[#435](https://github.com/kurochan001/kirimasim/issues/435) の `const'(k) == k` では `KL-SVA-013` が 1 件でした。これらはソースの読み方を示す例です。シミュレータの不具合の有無は判定しません。

`KL-TB-020` の着想元は [kirimasim-regress の実行記録](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/notes/m1c-proposal.ja.md#L31-L44)です。記録された版の `vvp -n` では `$error` の後に `$finish` を実行しても終了値は 0 で、アダプターはログも確認します。[回帰試験](../tests/test_series_tb.py)では直後の `$finish` を検出し、`$fatal` や別分岐は除外しました。

**再現手順**　ビルド後、最初のコマンドで 11 規則の検出例と対照例を含む 7 スイートを実行できます。続いて表の 13 入力を検査する場合だけ、隣のディレクトリに 5 リポジトリの履歴を用意します。既に取得済みなら clone を省けます。スクリプトは固定したコミットを `git show` で読み、解析完了と各件数を検証して、該当箇所を JSON で表示します。

```sh
ctest --test-dir build -R '^series_' --output-on-failure
for repo in kirimasim-bench kirimasim-formal-native kirimasim-formal kirimasim-regress kirimasim-ams
do
  git clone "https://github.com/kurochan001/$repo.git" "../$repo"
done
python3 tools/evaluate_series.py --binary build/kirima-lint
```

履歴を別の場所に置く場合は `--repos` で親ディレクトリを指定します。W2 の修正とその親の両方が必要です。

**既存入力への影響**　[同じ 2,040 ファイル・2,976 構成](#suite-pitfalls)で[変更前](https://github.com/kurochan001/kirima-lint/tree/7d4b4c7406985994576f34e43f5a161a82e8b7ec)と比べ、既定と従来の `*-pitfalls.toml` の終了値、規則 ID、行、重大度、`fingerprint` がすべて一致しました。未完了は従来どおり 6 構成です。`rtl-series.toml` または `tb-series.toml` を適用すると、新規則は 9 ファイルで計 15 件（`KL-SVA-013` が 1 件、`014` が 9 件、`016` が 5 件）を報告し、終了値は変わりませんでした。意図的に境界を試す入力を含むため、15 件を不具合数には換算しません。AMS 設定はこの一括評価の対象外です。

<a name="verification"></a>

## 加算器、競合、タイミング、UVM の静的解析

[10 規則の検出条件と参照元](rules/README.ja.md#verification) · [固定版での比較](../tools/evaluate_verification.py) · [実 UVM の対照試験](../tools/evaluate_verification_uvm.py)

2027-01-01 に 4 リポジトリの固定版で 16 構成を解析し、UVM パッケージを指定してさらに 2 構成を確認しました。表は対象規則の件数です。シミュレーションは実施していません。

| 入力 | 規則 | 確認結果 |
|---|---|---|
| kirima-db の加算器 | `KL-RTL-053` | 8 ビットの加算結果を 9 ビットに広げる 6 行目で 1 件。`adder_fixed.sv` は 0 件 |
| 幅変換・DMA・ディスクリプター DMA | `KL-TB-021` | [aabb243](https://github.com/kurochan001/lsi-verification-handbook/tree/aabb243ffcc5ae33b3bd06cc387a39840b5c3056) では幅変換 1 件。`STALL_PERIOD=0` で通常 DMA は 0 件、ディスクリプター DMA は 1 件。`2` では順に 1 件と 2 件。重複を除くと 4 か所。[bfa9e79](https://github.com/kurochan001/lsi-verification-handbook/commit/bfa9e79f793166c1bccf81d2bd208592d728e8cc) は 5 構成すべて 0 件 |
| kirimasim-bench の W2 | `KL-TB-023` | `tb.sv` の 101 行目に 1 件。解除前の待ちを立ち下がりに変更すると 0 件。CPU 部分はポート宣言のみ |
| kirimasim-vscode の timing.sv | `KL-TB-024` | 4 → 5 ns と 10 → 11 ns は要求 3 ns に対して各 1 ns。16・19 行目の 2 件が、待ち時間を 3 ns に変えると 0 件 |
| kirima-db の UVM レコーダー | `KL-TB-022` | `adder_tb.sv` の 16 行目に 1 件。複数のメソッドから使われる同じファイルのオープンを一度だけ報告 |
| handbook の [reg_seq_pkg.sv](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-reg-sequences/tb/reg_seq_pkg.sv#L235-L239) | `KL-UVM-022` | SCRATCH と STATUS の一括除外を 235・236 行目で検出。237〜239 行目の個別除外は対象外 |

別に [Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) を `UVM_NO_DPI` で読み込み、リソースの直接登録とラッパー経由の登録、期待値の取り残し、FIFO 仲裁の 4 例を調べました。`KL-UVM-022`〜`024` は検出例で各 1 件、対照例 4 件とライブラリ内では 0 件でした。`KL-RTL-054` と `KL-TB-025` はそれぞれ [Z の保持](rules/guide/KL-RTL-054.md)と [null の扱い](rules/guide/KL-TB-025.md)の最小例で確認しました。

**既存規則への影響**　[2,040 ファイルの 2,976 構成](#suite-pitfalls)で、既定設定および既存の `rtl-series.toml`・`tb-series.toml` を [311d8a1](https://github.com/kurochan001/kirima-lint/tree/311d8a1b950863a483702d636c1260843675876a) と比較しました。終了値、規則 ID、行、重大度、`fingerprint` は全件一致し、従来からの解析未完了は 6 構成でした。新しい設定例で増えたのは [test_array_nba_part_select_index.sv](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch7/test_array_nba_part_select_index.sv#L66) と [test_always_ff_corner.sv](https://github.com/kurochan001/kirimasim-tests/blob/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests/ch9/test_always_ff_corner.sv#L238) の `KL-TB-023` 各 1 件です。いずれも立ち上がり待ち直後の `rst_n = 1` です。終了値に変化はなく、実行時の不具合の有無は未判定です。

**再現手順**　ビルド後に最初のコマンドだけで今回追加した 5 組のテストを実行できます。固定版の比較には次の 4 リポジトリの履歴を使います。既に取得済みの場合はクローンを省略し、親ディレクトリを変えるときは `--repos` を指定します。

```sh
ctest --test-dir build -R '^(verify_|verification_guides)' --output-on-failure
for repo in kirima-db kirimasim-bench kirimasim-vscode lsi-verification-handbook
do
  git clone "https://github.com/kurochan001/$repo.git" "../$repo"
done
python3 tools/evaluate_verification.py --binary build/kirima-lint
```

実 UVM を使う場合は、配布アーカイブ（SHA-256 `4664ac015f23c72106dd785906aa874d70932ea63f74b85de1e32fa5339c15eb`）を展開し、`uvm_pkg.sv` のあるディレクトリを指定します。次の 1 本目が表の全 18 構成、2 本目が検出例と対照例の計 8 例です。

```sh
src=../1800.2-2020.3.2/src
python3 tools/evaluate_verification.py --binary build/kirima-lint --uvm-src "$src"
python3 tools/evaluate_verification_uvm.py --binary build/kirima-lint --uvm-src "$src"
```

<a name="runtime"></a>

## 検証環境の動作漏れを調べる 6 規則

[検出条件と図解](rules/README.ja.md#runtime) · [設定例](../examples/tb-runtime.toml)

検出条件は IEEE 1800-2023 の規定と自作の最小例から決めました。2027-01-01 に macOS で、slang `9ab65473` を使って静的に検査しました。シミュレーションは実行していません。表の件数は新しい 6 規則の指摘だけを数えています。

| 入力 | 解析した範囲 | 指摘 |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | 24,896 ファイルを 1 件ずつ検査し、21,575 件で解析が完了。残り 3,321 件は終了値 2 | `KL-COV-011` が 20 ファイルで 24 件。ほかの 5 規則は 0 件 |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820) | 5 構成すべて完了 | 0 件 |
| [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/7ebb1c962f49276fe19670221043f298e0581467) | 先頭の 1 構成が完了 | 0 件 |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/e5ea8120bea68376c005914488476633c1e0b90a) | 2,829 ファイルのうち、関連する構文を含む 568 件を検査し、555 件で完了 | 0 件 |
| [走査中の削除の再現例](https://github.com/kurochan001/kirimasim-uvm-tests/blob/e5ea8120bea68376c005914488476633c1e0b90a/docs/repro/2026-12-04/unregister_foreach_delete.sv) | 1 ファイル | `KL-TB-026` が 1 件 |

`KL-COV-011` の 24 件は、どれも同じファイル内で一度もサンプルされない covergroup です。オプション、文法、不正な記述を確かめるテストなので、不具合数には換算しません。UVM テンプレートと DDR には、該当する要素を見つけて削除し、すぐ `break` または `return` する `foreach` があります。これらは設計どおり指摘しませんでした。

**変異での確認**　UVM テンプレートの一時的なコピーに、誤りを 1 件ずつ加えました。

| 加えた誤り | 件数 | 検出 |
|---|---:|---|
| `delete` 直後の `break` または `return` を削除 | 3 | 3 件とも `KL-TB-026` |
| `cg_next.sample(...)` の呼び出しを削除 | 1 | `KL-COV-011` |
| `join_none` の直後に `join_any` と `disable fork` を追加 | 1 | `KL-TB-027` |
| インターフェースの `default disable iff` を逆極性に変更 | 2 | 0 件 |

最後の 2 件は `KL-SVA-017` の対象外です。この規則は同じモジュールの `always_ff` にある非同期リセットから極性を決めます。このテンプレートではリセットするレジスタが別のモジュールにあります。

**未確認の点**　`KL-TB-028`、`KL-RAND-005`、`KL-SVA-017` は上の入力と変異のどちらでも指摘がなく、自作の例を使う回帰試験だけで確認しました。実案件での誤検出率は 6 規則とも未測定です。

**既存の検査への影響**　`KL_WITH_TIDY=OFF` のビルドで、規則を追加する前の [`483382f`](https://github.com/kurochan001/kirima-lint/tree/483382fa3447a78faeeae4c9eb28bfe1bced698c) と比べました。kirimasim-tests から一定間隔で選んだファイルを、`rtl` と `tb` の既定設定、および設定例にある従来の選択式 102 規則を加えた設定で検査しました。延べ 14,940 回で、終了値と指摘の内容がすべて一致しました。

**再現手順**　ビルド後、6 規則の検出例、対照例、図解ガイドの掲載例を含む 6 スイートを実行できます。外部リポジトリの一括測定に使ったスクリプトは収録していません。

```sh
ctest --test-dir build -R '^runtime_' --output-on-failure
```

<a name="soc"></a>

## RISC-V SoC の 6 規則と 18 構成の静的解析

[規則ごとの条件と図解](rules/README.ja.md#soc) · [再現スクリプト](../tools/evaluate_soc.py) · [kirimasim-riscv-soc `6156193`](https://github.com/kurochan001/kirimasim-riscv-soc/tree/6156193a676473f1da41e8eac26a6f68a2cfa229)

### 上流の検証記録

- **Sv39 の命令ページフォルト**　実行禁止ページに分岐した試験で、未使用の CV-X-IF を全ビット 0 にしたため `compressed_ready` を待ち続け、[8,192](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/results/cva6-m7a-5.json#L128) サイクルの上限に達しました。ready を立てて命令を拒否する修正後は [936](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/results/cva6-m7a-5-cvxif.json#L141) サイクルで完了しました。`KL-TB-029` が見るのは、この違いを生んだポート接続です。
- **例外入口の選択**　[CVA6 M7a-4](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/CVA6.ja.md#L77-L88) の単独再現例では、入力値が異なると kirimasim 0.7.5 VM が 2 ns で収束せず、1 経路 1 代入に変えた場合は 4 ns で完了しました。`KL-RTL-056` はこの版で確認されたパターンに絞りました。
- **割り込みと監視**　[CVA6 M7a-6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/CVA6.ja.md#L122-L148) で確認したタイマの再設定と PLIC のしきい値、[Ibex M6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/docs/IBEX.ja.md#L96-L106) の応答欠落と重複注入を対照例の根拠にしました。12 サイクル目の欠落は `d_response`、13 サイクル目の重複は `d_idle` だけが検出しています。片方だけでは両方の故障を検出できません。

### kirima-lint での確認

2027-01-01 に下表の全 18 構成で解析が完了しました。上流のシミュレーションは再実行していません。変異は検出力を確かめるための一時的な変更です。指摘件数は対象規則だけを数えます。

| 入力と条件 | 構成 | 結果 |
|---|---:|---|
| CV-X-IF の接続を [225eea1](https://github.com/kurochan001/kirimasim-riscv-soc/blob/225eea1c1558e71084f52b1acd7aa01dc530ca54/sim/cva6/core.svh#L7) と [49704d4](https://github.com/kurochan001/kirimasim-riscv-soc/blob/49704d4a52aa0a4586cee9a3ab94d76f23c6b903/sim/cva6/core.svh#L8-L10) から抽出し、ポート宣言を補った例 | 2 | `KL-TB-029` は修正前 1 件、修正後 0 件。未接続出力に対する slang の警告は別集計 |
| [vector_repro.sv](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/vector_repro.sv) 全体、`VECTOR_MUX` の定義なし・あり | 2 | `KL-RTL-056` は 20 行目に 1 件、定義時は 0 件 |
| Ibex の `soc_bus.sv` と `uart.sv` 全体、CVA6 の `config.svh` から取り出した許可付きタイマ比較 | 5 | 元の 2 構成は 0 件。Ibex の `>` と `==`、CVA6 の `>` は `KL-RTL-055` が各 1 件 |
| `io_devices.svh` と `linux_devices.svh` の割り込み通知式 | 5 | 元の 2 構成は 0 件。`>=` にした場合、`KL-RTL-057` は S 側のみの 2 例で各 1 件、M・S 両方の例で 2 件 |
| `verification.svh` の 4 プロパティと `soc_tb.sv` の終了処理を抜粋 | 4 | 元の監視は 0 件。`d_response` または `d_idle` を取り除くと `KL-SVA-018` が各 1 件。プロパティを残し `#1` だけを除くと `KL-TB-030` が 1 件 |

**互換性**　[同じ 2,040 ファイルの 2,976 構成](#suite-pitfalls)で、既定設定と既存の `rtl-verification.toml`・`tb-verification.toml` を [`550f2d1`](https://github.com/kurochan001/kirima-lint/tree/550f2d1f820f55db6dee09197921dfa4fa202fce) と比較しました。終了値、規則 ID、行、重大度、記録された `fingerprint` が一致しました。新規則を該当プロファイルごとに 3 件ずつ選択しても、新たな指摘や終了値の差はありませんでした。従来から 6 構成が解析未完了です。

**再現手順**　先頭のコマンドで今回追加した 5 組の回帰テストを実行できます。次の 2 行は固定したリビジョンでの比較用です。既に履歴を取得している場合はクローンを省略できます。抽出例の行番号はスクリプトで作った入力内の位置です。

```sh
ctest --test-dir build -R '^soc_' --output-on-failure
git clone https://github.com/kurochan001/kirimasim-riscv-soc.git ../kirimasim-riscv-soc
python3 tools/evaluate_soc.py --repo ../kirimasim-riscv-soc --binary build/kirima-lint
```

<a name="handbook"></a>

## LSI 検証手引きから得た 10 規則と修正前後の比較

[規則ごとの条件と図解](rules/README.ja.md#handbook) · [再現スクリプト](../tools/evaluate_handbook.py) · [lsi-verification-handbook `81480a8`](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85)

### 修正前後のソースでの確認

2027-01-01 に macOS で、slang `9ab65473` を使って静的に検査しました。下表は再現スクリプトの全 25 構成です。件数は対象規則だけを数えます。

| 入力 | 構成 | 結果 |
|---|---:|---|
| AXI 応答の並べ替え（[修正](https://github.com/kurochan001/lsi-verification-handbook/commit/980d87cea08fcfe1c9522c309f130363b19db5f3)の前後） | 2 | `KL-RTL-058` は修正前に書き込み用と読み出し用で計 2 件、修正後 0 件 |
| 性能計測（[修正](https://github.com/kurochan001/lsi-verification-handbook/commit/45f853d93a9cd7a8a6976bd0c51b14ac0d35842f)の前後、`SLOTS` は 2 と既定の 4） | 4 | `KL-RTL-059` は修正前の `SLOTS=2` だけで 1 件。全要素を数える `SLOTS=4` と修正後は 0 件 |
| APB レジスタと APB UART（[修正](https://github.com/kurochan001/lsi-verification-handbook/commit/0c037651409e49317409a4bbba2622878dbd89c5)の前後） | 4 | `KL-RTL-062` は修正前に各 1 件、修正後 0 件 |
| 活性化関数の誤差判定（[修正](https://github.com/kurochan001/lsi-verification-handbook/commit/3dfd03a9cd96391a17005cd4d36efecbdf35bc49)の前後） | 2 | `KL-TB-031` は修正前 1 件、修正後 0 件 |
| MXFP4 の期待値（[修正](https://github.com/kurochan001/lsi-verification-handbook/commit/7cc489cf593dc71090f0cc595aa260e86130154d)の前後） | 2 | `KL-TB-032` は修正前 1 件、修正後 0 件 |
| [スキャン回路](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-scan-atpg/rtl/scan_logic.sv)と、故障の入力を関数の引数から外した変異 | 2 | `KL-RTL-060` は現行版 0 件、変異では 7 本の配線に各 1 件 |
| [SVA の評価用 6 例](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/probes/eval.sv)と[順序の検査](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/sva/pat_order.sv) | 7 | `KL-SVA-019` は誤判定が記録された 5 例で各 1 件、正しく判定する 2 例は 0 件 |
| 現行版に残る記述（[画像 DMA](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-image-soc/rtl/image_dma.sv#L31) と[上位 K 件の検証用コード](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-topk/topk_formal.sv#L35)） | 2 | `KL-RTL-062` と `KL-RTL-060` が各 1 件 |

画像 DMA は、単体のシミュレーションでも指摘どおりに動きました。リセット中に書いた値は `pready = 1` で受理され、解除後のレジスタには残りません。この DMA を組み込んだ例では CPU のリセット解除が後になるため、同じ書き込みは起こりません。上位 K 件のコードは Yosys での証明だけに使われています。

`KL-RTL-061`、`KL-SVA-020`、`KL-COV-012` には修正前のソースが残っていません。[検証の記録](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/PROVENANCE.ja.md)と自作の最小例から条件を決めました。`KL-COV-012` の元の事例はアナログ回路の試験で、起動時のリセットを動作中のリセットとして数えていたものです。

### 掲載例の動作

図解に載せた 10 組を実際に動かし、検出例で問題が起き、対照例で起きないことを確かめました。Icarus Verilog 14.0 開発版で `KL-RTL-058`〜`062`、`KL-TB-031`〜`032`、Verilator 5.052 と 5.054 で `KL-SVA-019` と `KL-COV-012`、Yosys 0.70 で `KL-SVA-020` を実行しました。

### Verilator のシーケンスの実測

規格から求めた違反サイクルと、各版の報告を比べました。両版で同じ波形を使い、値は規格どおりに判定すべき時刻を手計算で決めています。

| 形 | 期待する違反 | 5.052 | 5.054 |
|---|---|---|---|
| `a \|=> !c[*0:6] ##1 (c && w==1)` | 10 | 4、9、10 | 4、9、10 |
| `a \|=> !c[*0:$] ##1 (c && w==1)` | 10 | なし | なし |
| `a \|=> c[->1] ##0 (w==1)` | 10 | なし | なし |
| `a \|=> (!a) throughout c[->1]`、次のサイクルで完了 | なし | 6 | 6 |
| `(a, x = v) ##1 c \|-> w == x` | 11 | 11 | 11 |
| `(a, x = v) ##2 c \|-> w == x` | 12 | 4、12 | 4、12 |
| `(a, x = v) ##1 c[->1] \|-> w == x` | 10 | 5、10 | 5、10 |
| `a ##[1:5] c \|-> w==1` | 10 | なし | 10 |
| `a \|-> ##[1:5] c ##1 b` | 7、12 | なし | 未対応のエラー |
| `a \|=> c[->1]`、`a ##1 c[->1] \|-> w==1`、`a \|-> ##[1:$] (c && w==1)`、`a \|=> (!a) until_with c` | 各波形の規格値 | 一致 | 一致 |

`##2` の例は、`v` を同じ値に保つと正しく判定されました。取り込んだ値の代わりに、後の `v` を使っていると考えられます。原因のソースは調べていません。

### 指摘の量

| 入力 | 解析した範囲 | 指摘 |
|---|---|---|
| lsi-verification-handbook `81480a8` の全 `.sv`・`.v` | 設計の検査対象と各ファイルの最上位モジュールから作った 1,119 構成。1,070 構成で完了し、49 構成は UVM や生成ファイルがないため未完了 | 上の表にある 3 件のほか、JTAG の試験用モデルで `KL-RTL-062` が 1 件 |
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | 24,896 ファイルを 1 件ずつ、`rtl` と `tb` の両方で検査。どちらも 21,575 件で解析が完了し、残り 3,321 件は終了値 2 | `KL-SVA-019` が 3 ファイルで 4 件、`KL-RTL-060` が 1 件。ほかの 8 規則は 0 件 |

kirimasim-tests の 5 件は、どれも規則の対象そのものです。`KL-SVA-019` の 4 件は 5.052 で違反を見逃す範囲付き遅延、`KL-RTL-060` の 1 件は関数が直接読む信号への追従を確かめるテストでした。これらのファイルは単独で検査しており、設計全体での誤検出率は測定していません。

**既存の検査への影響**　規則を追加する前の [`3e388da`](https://github.com/kurochan001/kirima-lint/tree/3e388da5a30ba18922d68ac120408906b358a255) と比べました。kirimasim-tests から一定間隔で選んだ 2,075 ファイルを、`rtl` と `tb` の既定設定、および従来の選択式 137 規則を加えた設定で検査しました。延べ 8,300 構成で、終了値と JSON の出力がすべて一致しました。ファイル順の指定が必要な `KL-TB-008` は含みません。

**再現手順**　ビルド後、先頭のコマンドで 3 組の回帰試験を実行できます。次の 2 行は、固定したリビジョンでの比較用です。

```sh
ctest --test-dir build -R '^handbook_' --output-on-failure
git clone https://github.com/kurochan001/lsi-verification-handbook.git ../lsi-verification-handbook
python3 tools/evaluate_handbook.py --repo ../lsi-verification-handbook --binary build/kirima-lint
```

<a name="semantics"></a>

## 言語仕様で決まる値と実行順を調べる 11 規則

[検出条件と図解](rules/README.ja.md#semantics) · [RTL の設定例](../examples/rtl-semantics.toml) · [TB の設定例](../examples/tb-semantics.toml)

検出条件は IEEE 1800-2023 の規定と自作の最小例から決めました。2027-01-01 に macOS で、slang `9ab65473` を使って静的に検査しました。シミュレーションは実行していません。表の件数は新しい 11 規則の指摘だけを数えています。

| 入力 | 解析した範囲 | 指摘 |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1) | エラーを期待しない実行用の 5,856 ファイル。一部は `rtl` と `tb` の両方で検査し、延べ 7,152 回のうち 7,061 回で完了。残り 91 回は終了値 2 | 35 ファイルで 78 件。内訳は下の表 |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | 2,842 ファイルから選んだ 500 件（関連する構文を含む 350 件と、残りから無作為に 150 件）。406 件で完了。UVM は Accellera 2020.3.1 | 0 件 |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) | 5 構成を `rtl` と `tb` で検査し、すべて完了 | 0 件 |

| kirimasim-tests で指摘が出た規則 | 件数 | ファイル | 指摘された記述 |
|---|---:|---:|---|
| `KL-TB-037` | 53 | 22 | 時間精度より細かい遅延。多くは丸め自体を確かめるテスト |
| `KL-SVA-021` | 12 | 6 | 上限のない `##[m:$]`、`[->n]`、`[=n]` |
| `KL-TB-040` | 8 | 2 | `@(posedge clk)` の直後に読むクロッキング変数 |
| `KL-RTL-063` | 2 | 2 | 32 ビットの変数に入れる 8 ビットと 16 ビットのストリーム |
| `KL-TB-033` | 2 | 2 | 変数と `$time` を読む静的変数の初期値 |
| `KL-TB-034` | 1 | 1 | 静的な関数の再帰 |

78 件のソースをすべて読み、検出条件に当てはまることを確かめました。どれも言語の動作を調べるためのテストなので、不具合数には換算しません。初版の `KL-TB-035` は `release` の対象を値の読み出しと誤認していました。この測定で見つけて直し、回帰試験に加えました。

**変異での確認**　UVM テンプレートの一時的なコピーに、誤りを 1 件ずつ加えました。17 件とも、狙った規則だけが 1 件ずつ指摘しました。

| 加えた誤り | 件数 | 検出 |
|---|---:|---|
| 仮想インターフェースの `@(….cb)` をクロックのエッジに変更 | 4 | `KL-TB-040` |
| 監視タスクを起動する `join_none` の直後に `wait fork` を追加 | 9 | `KL-TB-038` |
| アサーションの後件を `##[1:$]` に変更 | 3 | `KL-SVA-021` |
| クロックの半周期を整数の `5 / 2` に変更 | 1 | `KL-TB-036` |

**未確認の点**　`KL-TB-035`、`KL-TB-039`、`KL-RAND-006` は上の入力と変異のどちらでも指摘がなく、自作の例を使う回帰試験だけで確認しました。実案件での誤検出率は 11 規則とも未測定です。

**既存の検査への影響**　規則を追加する前の [`05562de`](https://github.com/kurochan001/kirima-lint/tree/05562de53103bd3fdd2753a736082be0a2b66885) と、`KL_WITH_TIDY=ON` のビルドで比べました。kirimasim-tests の 2,040 ファイル、2,976 構成を、既定の設定と `*-pitfalls.toml` で検査しました。延べ 5,952 回で、終了値と指摘の内容がすべて一致しました。

**再現手順**　ビルド後、11 規則の検出例、対照例、図解ガイドの掲載例を含む 6 スイートを実行できます。外部リポジトリの一括測定に使ったスクリプトは収録していません。

```sh
ctest --test-dir build -R '^semantics_' --output-on-failure
```

<a name="suite-findings"></a>

## kirimasim-tests の修正履歴とツールの差から得た 11 規則

[検出条件と図解](rules/README.ja.md#suite-findings) · [RTL の設定例](../examples/rtl-suite.toml) · [TB の設定例](../examples/tb-suite.toml)

2027-01-02 に macOS で、slang `9ab65473` を使って測定しました。表の件数は新しい 11 規則の指摘だけを数えています。

### 修正前後のソースでの確認

| 元の事例 | 規則 | 修正前 | 修正後 |
|---|---|---:|---:|
| [遅延アサーションの監視](https://github.com/kurochan001/kirimasim-tests/commit/4e9c592684e53cdfc414eaf2851132932348deaa) | `KL-RTL-066` | 1 | 0 |
| [#4](https://github.com/kurochan001/kirimasim-tests/issues/4) [VPI で読む状態機械](https://github.com/kurochan001/kirimasim-tests/commit/4cd51898aaf89f991dbc843c2273a26235b43d6d) | `KL-TB-047` | 1 | 0 |
| [#90](https://github.com/kurochan001/kirimasim-tests/issues/90) [シーケンスのメソッド](https://github.com/kurochan001/kirimasim-tests/commit/67b4acd9cd06db9227a97ab9255fed97b275ab65) | `KL-TB-047` | 1 | 0 |
| [#109](https://github.com/kurochan001/kirimasim-tests/issues/109) [2 本のクロックのエッジ](https://github.com/kurochan001/kirimasim-tests/commit/bf788cd1192fc477d9d5498126920488bc650758) | `KL-TB-048` | 1 | 0 |
| [#42](https://github.com/kurochan001/kirimasim-tests/issues/42) [既定の出力スキュー](https://github.com/kurochan001/kirimasim-tests/commit/d41ba3533ad383042b2723ba1b30b68afadd4246) | `KL-TB-049` | 2 | 2 |

[#42](https://github.com/kurochan001/kirimasim-tests/issues/42) は期待値だけを直した修正です。更新前の値を読むことを確かめるテストなので、修正後も同じ 2 か所が残ります。

### 指摘の量

| 入力 | 解析した範囲 | 指摘 |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1) | 章ごとのディレクトリ直下にある 7,943 ファイルを、`rtl` と `tb` で 1 件ずつ検査。どちらも 6,010 件で完了し、エラーを期待するテストや複数ファイルの構成を含む 1,933 件は終了値 2 | 92 ファイルで 219 件。内訳は下の表 |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | 2,829 ファイルを `tb` で検査し、2,647 件で完了。UVM は Accellera 2020.3.2 | `KL-TB-051` が 7 か所。すべて `$fatal` と `final` を組み合わせたテスト |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) と [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | 有効な 8 構成を `rtl` と `tb` で検査し、すべて完了 | 0 件 |

| kirimasim-tests で指摘が出た規則 | 件数 | ファイル | 指摘された記述 |
|---|---:|---:|---|
| `KL-TB-050` | 177 | 66 | 仮想メソッド 149、キューの範囲選択 22、文字列 3、`disable fork` 2、`wait` 1 |
| `KL-TB-051` | 18 | 16 | `final` 9、大きな 10 進数 5、ストリーム 2、`stop()` 2 |
| `KL-RTL-068` | 13 | 8 | typedef の次元 10、符号付き要素 3 |
| `KL-RTL-069` | 7 | 5 | 大きな 10 進数 5、ストリーム 2 |
| `KL-TB-049` | 4 | 2 | クロッキングブロックの出力スキューを確かめるテスト |

ツールの差を調べる 4 規則の指摘は、規格への適合を確かめるテストの対象そのものです。指摘が出たファイルのうち、そのツールで期待どおりに動いたと記録されたものは 0 件でした。初版では、派生クラスで上書きされていても実体が一つに決まるハンドルと、`wait (q.size() != 0)` まで指摘していました。この測定で見つけて除外し、回帰試験に加えました。

`KL-TB-050` は、初版では UVM のソースに多数の指摘を出しました。Icarus Verilog 13.0 は UVM 2020.3.2 をコンパイルできないため、`uvm_pkg` を含む入力を対象から外しました。

### 変異での確認

| 入力と変更 | 変異 | 検出 |
|---|---:|---|
| kirimasim-tests で、クロックがあるテストの唯一の `$finish` を削除 | 438 | `KL-TB-047` が 419。残り 19 は `$fatal` を呼ぶ 8 件と `program` を使う 11 件で、対象外の形 |
| UVM テンプレートと DDR で、`if (!$cast(…))` を `void'($cast(…))` に変更 | 2 | `KL-TB-053` が 2 |
| kirimasim-tests で、組み合わせ回路の中間変数への代入と、それを読む文を交換 | 2 | `KL-RTL-066` が 2 |
| kirimasim-tests で、`'1` を入れたパラメーターの型と範囲を削除 | 1 | `KL-RTL-067` は 0。値を `$display` に渡すだけで、幅の広い式や代入先がないため対象外 |

件数は解析が完了した変異だけです。ほかに `$finish` の削除 25 件と文の交換 2 件は、解析が完了しなかったため除きました。

UVM の環境では `uvm_pkg` 自体が `$finish` を呼ぶため、`run_test` の呼び出しを消しても `KL-TB-047` は反応しません。

### 掲載例の動作

図解の 11 組を 3 種類のシミュレータで実行しました。「差」は、検出例の結果が対照例と異なった（誤りが表面化した）ことを示します。

| 規則 | 規格どおりの検出例の結果 | Icarus 13.0 | Verilator 5.054 | kirimasim 0.7.5 |
|---|---|---|---|---|
| `KL-RTL-066` | 古い値の 1 | 差（1） | 4 | 差（1） |
| `KL-RTL-067` | 1 ビットなら `01` | 差（`01`） | 差（`01`） | 差（`01`） |
| `KL-RTL-068` | -4 | 差（124） | -4 | -4 |
| `KL-RTL-069` | `00000000B2D05E00` | 一致 | 差（`FFFFFFFFB2D05E00`） | 一致 |
| `KL-TB-047` | 終わらない | 差 | 差 | 差 |
| `KL-TB-048` | どちらも許される | 差（表示なし） | 差（表示なし） | 表示あり |
| `KL-TB-049` | 更新前の 0 | 未対応 | 差（0） | 差（0） |
| `KL-TB-050` | 2 要素 | 差（4 要素） | 2 要素 | 2 要素 |
| `KL-TB-051` | `final` を実行 | 実行 | 差（実行しない） | 実行 |
| `KL-TB-052` | `done` を表示しない | 表示 | 表示 | 差（表示なし） |
| `KL-TB-053` | 前の値の 7 | 未対応 | 差（7） | 差（7） |

Icarus Verilog と Verilator の形は、それぞれ別の最小例でも確かめました。Verilator 5.052 の結果は kirimasim-tests の[差の記録](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052)によるもので、今回は 5.054 だけを実行しました。

**未確認の点**　`KL-RTL-067` と `KL-TB-052` の検出は、自作の最小例だけで確認しました。`KL-RTL-067` は、型のない `'1` を `$display` に渡すだけの場合、表示が変わっても指摘しません。実案件での誤検出率は 11 規則とも未測定です。

**既存の検査への影響**　規則を追加する前の [`0834ce2`](https://github.com/kurochan001/kirima-lint/tree/0834ce2171f06f07fe459e18e5d08f26ead3d013) と比べました。[同じ 2,040 ファイル、2,976 構成](#suite-pitfalls)を、既定の設定と、`KL-TB-008` を除く従来の選択式の全規則で検査しました。延べ 5,952 回で、終了値と指摘の内容がすべて一致しました。

**再現手順**　ビルド後、11 規則の検出例、対照例、図解ガイドの掲載例を含む 4 スイートを実行できます。外部リポジトリの一括測定に使ったスクリプトは収録していません。

```sh
ctest --test-dir build -R '^suite_' --output-on-failure
```

<a name="uvm-suite"></a>

## kirimasim-uvm-tests から得た 7 規則

[検出条件と図解](rules/README.ja.md#uvm-suite) · [設定例](../examples/tb-uvm-suite.toml) · [評価スクリプト](../tools/evaluate_uvm.py)

**根拠**　検出条件は IEEE 1800-2023、IEEE 1800.2-2020、Apache-2.0 で公開された [Accellera UVM 2020.3.2](https://www.accellera.org/downloads/standards/uvm) のソースと、自作の最小例から決めました。調べる箇所は [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) の結果から選びました。その[公開結果](https://github.com/kurochan001/kirimasim-uvm-tests/actions/runs/53046942322)は参考情報です。2026-12-31 の kirimasim 0.7.5 による実行で、Accellera UVM 2020.3.2 と [Kirima UVM v2020.3.2-1](https://github.com/kurochan001/kirima-uvm/tree/7260efe885abf9a58dcc9ae7b0da41b5ad2b9734) の fix モードの結果を含みます。この評価ではシミュレーションを実行していません。

**静的解析**　2027-01-02 に macOS arm64 で、[`3852513`](https://github.com/kurochan001/kirima-lint/tree/3852513cd10271a176a243fc8ed1316489c43767) に 7 規則を加えた版を使いました。[`801e229`](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) のスイートにある 2,829 個のテストファイルすべてを、ライブラリごとに解析しました。Release ビルド、`KL_WITH_TIDY=ON`、slang `9ab65473` です。Kirima UVM の 2 版は、fix モードとして `KIRIMA_UVM_FIX_ALL` を定義しました。

| ライブラリ | 完了 | 未完了（展開での失敗を期待） | 未完了（その他） |
|---|---:|---:|---:|
| Accellera 2020.3.2 | 2,647 | 99 | 83 |
| [Kirima v2020.3.2-1](https://github.com/kurochan001/kirima-uvm/tree/7260efe885abf9a58dcc9ae7b0da41b5ad2b9734) の fix モード | 2,703 | 100 | 26 |
| [Kirima v2020.3.2-2](https://github.com/kurochan001/kirima-uvm/tree/ea64f614826a57aedfca7a62e0f690b1ccb32e29) の fix モード | 2,703 | 100 | 26 |

slang のエラーがあるファイルを未完了としました。異常系のテストには、virtual クラスの生成や抽象クラスの継承を意図して書いたものがあります。その他の多くは、ライブラリが宣言していないメンバーを使うテストです。

箇所は重複を除いて数えました。箇所を含むテストと、箇所を含む補助ファイルを読み込むテストを数えています。最後の列は、それらのテストの公開結果です。左が Accellera で不合格・fix モードで合格、右が両方で合格の件数です。

| 規則 | Accellera の箇所 | v2020.3.2-1 / -2 の箇所 | Accellera のテスト | 公開結果 |
|---|---:|---:|---:|---:|
| [`KL-TB-054`](rules/guide/KL-TB-054.md) | 0 | 外部 8 / 0 | 0 | – |
| [`KL-UVM-025`](rules/guide/KL-UVM-025.md) | 8 | 6 / 6 | 4 | 2 / 2 |
| [`KL-UVM-026`](rules/guide/KL-UVM-026.md) | 3 | 3 / 3 | 3 | 3 / 0 |
| [`KL-UVM-027`](rules/guide/KL-UVM-027.md) | 1 | 1 / 1 | 1 | 1 / 0 |
| [`KL-UVM-028`](rules/guide/KL-UVM-028.md) | 16 | 16 / 16 | 4 | 4 / 0 |
| [`KL-UVM-029`](rules/guide/KL-UVM-029.md) | 24 | 24 / 24 | 15 | 8 / 7 |
| [`KL-UVM-030`](rules/guide/KL-UVM-030.md) | 1 | 1 / 1 | 1 | 1 / 0 |

- 箇所を含む 28 テストのうち 19 件は、Accellera で不合格、fix モードで合格です。残る 9 件は両方で合格でした。指摘した記述を使いますが、違いには依存しません。たとえば `test_mam_cfg_modes_forward_89.sv` は、`mode` の値が保持されることを調べ、割り当てへの効果は調べません。規則は記述を指摘するため、これらの指摘は想定どおりです。
- `KL-UVM-025` は、`uvm_port_base` の派生クラスにある `get_connected_to` と `get_provided_to` を、3 ライブラリすべてで指摘しました。IEEE 1800.2-2020 5.5.2.9、5.5.2.10 はこれらを `pure virtual` と宣言していますが、3 ライブラリとも virtual ではありません。`uvm_resource_pool` の 2 箇所は、該当メソッドを fix モードで virtual と宣言する Kirima UVM では出ません。
- `KL-TB-054` は、スイート自身の記述には指摘がありません。Kirima v2020.3.2-1 の fix モードでは、`KIRIMA_UVM_*` マクロを展開した外部の 8 箇所を指摘しました。`uvm_vreg.svh` の書き込み 4 箇所、`uvm_mem_mam.svh` の読み出し 1 箇所、`uvm_reg_adapter.svh` の読み出し 3 箇所です。Accellera と v2020.3.2-2 では指摘がありません。
- 初版の `KL-UVM-025` は、`uvm_sequence_library_utils` マクロが宣言するメソッド 21 箇所も指摘していました。初版の `KL-UVM-027` は、補助メソッドでエラーを報告するスイートのテストを見逃していました。どちらもこの測定の前に直し、回帰試験に加えました。

**既存の検査への影響**　同じスクリプトの [UVM 呼び出し](#uvm-contracts)と [Kirima UVM](#kirima-uvm) の評価で、[`3852513`](https://github.com/kurochan001/kirima-lint/tree/3852513cd10271a176a243fc8ed1316489c43767) と比べました。どちらも JSON の出力が一致しました。前者は 2 ライブラリで 293 ファイル、後者は 2 ライブラリでスイートの 311 ファイルと対照例 97 ファイルです。CTest は 102 スイートすべて合格しました。

**未測定の点**　2,829 ファイルの解析は、`KL_WITH_TIDY=OFF`、ASan、UBSan の構成と Linux では再実行していません。回帰試験は [`7903eb6` の CI](https://github.com/kurochan001/kirima-lint/actions/runs/53163070132) で確認し、slang-tidy 付きの Linux と、ASan・UBSan 付きの macOS の両方で 102 スイートすべて合格しました。スイート以外の案件での誤検出率は、7 規則とも未測定です。

**再現手順**　ビルド後、2 スイートを実行します。2 行目は、3 ライブラリを含むスイートのローカルクローンを使い、2 分ほどかかります。

```sh
ctest --test-dir build -R '^uvm_suite' --output-on-failure
python3 tools/evaluate_uvm.py ../kirimasim-uvm-tests --suite-checks --jobs 8

<a name="issues"></a>

## kirimasim の検証と Issue から得た 15 規則

[検出条件と図解](rules/README.ja.md#issues) · [RTL の設定例](../examples/rtl-issues.toml) · [TB の設定例](../examples/tb-issues.toml)

規則の候補は [kirimasim](https://github.com/kurochan001/kirimasim/tree/be8c90ca02191bbfe89e4eced58f8d7bee82401f) の Issue、仕様書、回帰試験から選びました。検出条件は IEEE 1800-2023 の規定と自作の最小例から決めています。2027-01-02 に macOS で、slang `9ab65473` を使って静的に検査しました。この評価ではシミュレーションを実行していません。表の件数は新しい 15 規則の指摘だけを数えています。

| 入力 | 解析した範囲 | 指摘 |
|---|---|---|
| [kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/eea292de2aa6fb107127ade39b060a96949d2185) | エラーを期待しない実行用の 19,795 ファイル。うち 1,153 件は `rtl` でも検査。延べ 20,948 回のうち 20,845 回で完了し、残り 103 回は終了値 2 | 66 ファイルで 160 件。内訳は下の表 |
| [kirimasim の `tests/suite`](https://github.com/kurochan001/kirimasim/tree/be8c90ca02191bbfe89e4eced58f8d7bee82401f/tests/suite) | エラーを期待しない実行用の 27,603 ファイル。うち 2,173 件は `rtl` でも検査。延べ 29,776 回のうち 29,726 回で完了し、残り 50 回は終了値 2 | 1,470 ファイルで 1,615 件。内訳は下の表 |
| [lsi-verification-handbook](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85) | 例題 192 ディレクトリを `rtl` と `tb` で検査。127 件は全体で、ほかに 37 ファイルは単独で完了。13 ディレクトリと単独の 110 ファイルは終了値 2 | 11 本のテストベンチで `KL-TB-046` が 11 件 |
| [kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) | 2,842 ファイルから無作為に選んだ 500 件。456 件で完了。UVM は Accellera 2020.3.1 | 0 件 |
| [kirimasim-uvm-template](https://github.com/kurochan001/kirimasim-uvm-template/tree/560d47cf46e8723b152ce98564b1e285263ec348) と [kirimasim-uvm-ddr](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | 5 構成と 3 構成を `mixed` で検査し、すべて完了。設計がパラメーターを拒む 5 構成は対象外 | 0 件 |

| 規則 | kirimasim-tests の件数 / ファイル | `tests/suite` の件数 / ファイル | 指摘された記述 |
|---|---:|---:|---|
| `KL-COV-013` | 8 / 5 | 24 / 20 | 除外ビンですべて除かれた値と遷移のビン |
| `KL-RAND-007` | 0 | 13 / 13 | `i` の条件がない `a[i + 1]` と `a[i - 1]` |
| `KL-RAND-009` | 3 / 3 | 4 / 4 | `[100:102] := 1` のような範囲と、同じかより大きい重みの項目 |
| `KL-RAND-010` | 0 | 1 / 1 | `a.size() > 0` だけの制約 |
| `KL-RTL-064` | 0 | 7 / 7 | `always @*` の中の代入内遅延と待機 |
| `KL-SVA-022` | 142 / 51 | 1,102 / 1,041 | 回数を数える、または表示するパス動作 |
| `KL-SVA-023` | 3 / 3 | 5 / 4 | 再開のない `$assertoff` と `$assertkill` |
| `KL-TB-042` | 2 / 2 | 279 / 279 | 遅延の前後で書き込む `output` 引数 |
| `KL-TB-043` | 1 / 1 | 157 / 101 | `always_comb`、`always_latch`、`always @*` が読むメンバー |
| `KL-TB-044` | 1 / 1 | 23 / 23 | クラスのタスクの中にあるブロックの `disable` |

kirimasim-tests では指摘のあったファイルごとに 1 行を、生成した派生形の多い `tests/suite` では異なる書き方をすべて読み、検出条件に当てはまることを確かめました。どれも言語の動作を調べるためのテストなので、不具合数には換算しません。手引きの 11 本は、`clk` を初期値なしで宣言し、`initial` で 0 を代入し、`negedge clk` で刺激を与えるテストベンチです。

この測定で見つかった誤検出は直し、回帰試験に加えました。初めの版は、待つ処理自身が書く変数、同じ `always_comb` の中で作ったオブジェクト、オブジェクトに書き込むだけのメソッド、呼び出しが重ならないタスク、前件を確かめるパス動作を指摘していました。

`main` へ取り込む前のレビューでも、自作の例で問題を見つけて直しました。`KL-TB-045` は、次の回のデータを最後に読むループや、書式の末尾の空白文字で終わりまで読む `$fscanf` を指摘していました。`KL-RTL-064` は、マクロで書いた遅延の後の読み直しを見落とし、`wait` を検出していませんでした。`KL-SVA-023` は、条件付きで呼ぶタスクの中の `$assertoff` を指摘していました。`KL-TB-044` と `KL-TB-046` は、呼び出しの経路ごとに同じ関数をたどり、呼び出しが深いと終わらないことがありました。変更した 5 規則に関係する 10,780 構成を上の二つのテスト群から選び、直す前後の指摘がすべて一致することを確かめました。

**変異での確認**　UVM テンプレートの一時的なコピーに、誤りを 1 件ずつ加えました。21 件のうち 20 件で、狙った規則だけが 1 件ずつ指摘しました。

| 加えた誤り | 件数 | 検出 |
|---|---:|---|
| `ignore_bins` の範囲を、別のビンの値をすべて含むまで広げる | 2 | `KL-COV-013` が 2 件 |
| 含意にパス動作の計数を追加 | 15 | `KL-SVA-022` が 15 件 |
| `dist` の範囲の `:/` を `:=` に変更 | 2 | `KL-RAND-009` が 2 件 |
| クロックの初期値 1 を、宣言ではなく `initial` で代入 | 1 | `KL-TB-046` が 1 件 |
| `initial` に `$assertoff` を追加 | 1 | なし |

テンプレートには、一つのモジュールだけを再開する `$asserton(0, u_stat)` があります。`KL-SVA-023` は、設計のどこかに再開の呼び出しがあれば指摘しないため、最後の誤りを見逃しました。

**未確認の点**　`KL-RTL-065`、`KL-TB-041`、`KL-TB-045`、`KL-RAND-008` は上の入力と変異のどちらでも指摘がなく、自作の例を使う回帰試験だけで確認しました。実案件での誤検出率は 15 規則とも未測定です。

**既存の検査への影響**　規則を追加する前の [`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23) と、`KL_WITH_TIDY=ON` のビルドで比べました。kirimasim-tests の 1,000 ファイル、1,093 構成を、既定の設定と `*-pitfalls.toml` で検査しました。延べ 2,186 回で、終了値と指摘の内容がすべて一致しました。ASan と UBSan を適用した版でも、二つのテスト群から選んだ 600 ファイルを両方の設定例で検査しました。延べ 1,200 回で報告はありませんでした。

**再現手順**　ビルド後、15 規則の検出例、対照例、図解ガイドの掲載例を含む 7 スイートを実行できます。外部リポジトリの一括測定に使ったスクリプトは収録していません。

```sh
ctest --test-dir build -R '^issues_' --output-on-failure
```

<a name="constant"></a>

## 公開コードの実例から得た 3 規則と、既存 3 規則の見直し

[検出条件と図解](rules/README.ja.md#constant) · [RTL の設定例](../examples/rtl-constant.toml) · [TB の設定例](../examples/tb-constant.toml)

学会発表、質問サイト、公開プロジェクトの修正履歴を調べ、実例のある形を選びました。検出条件は IEEE 1800-2023 の規定と自作の最小例から決めています。シミュレーションは実行していません。

2027-01-02、[`3e0ab19`](https://github.com/kurochan001/kirima-lint/tree/3e0ab19a9c1a6d83b3e5c891cad5ee8524168e23) に今回の変更を加えた版で測定しました。環境は Ubuntu 24.04（Linux arm64）、GCC 13.3、Release、slang `9ab65473`、slang-tidy 組み込みです。

### 公開コードの実例

記載したモジュールをトップにして解析し、どれも完了しました。

| 規則 | 箇所 | 指摘した内容 |
|---|---|---|
| [`KL-RTL-070`](rules/guide/KL-RTL-070.md) | verilog-ethernet [`ptp_td_leaf.v` 914 行](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_td_leaf.v#L914)、[`ptp_clock_cdc.v` 724 行](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_clock_cdc.v#L724) | 24 ビットと 20 ビットの積分値を調べる `~time_err_int_reg == 0` が常に偽 |
| [`KL-RTL-070`](rules/guide/KL-RTL-070.md) | CVA6 [`ariane_regfile_fpga.sv` 112 行と 123 行](https://github.com/openhwgroup/cva6/blob/7d2b978773fc581087422eb3f7c90a8634202403/core/ariane_regfile_fpga.sv#L112-L123) | 5 ビットの番地を調べる `~waddr_i[j] != 0` が常に真 |
| [`KL-RTL-071`](rules/guide/KL-RTL-071.md) | verilog-ethernet [`arp.v` 50 行](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/arp.v#L50)、[`ip_complete.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ip_complete.v#L38)・[`udp_complete.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/udp_complete.v#L38)・[`udp_complete_64.v`](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/udp_complete_64.v#L38) の 38 行 | `125000000*30` が 3750000000 ではなく -544967296 |
| [`KL-RTL-071`](rules/guide/KL-RTL-071.md) | verilog-ethernet [`ip_complete_64.v` 38 行](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ip_complete_64.v#L38) | `156250000*30` が 4687500000 ではなく 392532704 |

CVA6 のモジュールは既定のパラメーターでは書き込みポートが 0 本なので、`NrCommitPorts` を 2 にして調べました。`KL-TB-055` は [OpenTitan の修正](https://github.com/lowRISC/opentitan/commit/db7b58618a904a9223fce5dd40d64997b26fba4f)を参考にした規則です。OpenTitan のソース自体は解析していません。

### 指摘の量

| 対象 | 解析が完了した範囲 | `KL-RTL-070` | `KL-RTL-071` | `KL-TB-055` |
|---|---|---:|---:|---:|
| 公開設計 20 リポジトリ（18 構成） | 844 ファイル、245,558 行 | 1 | 2 | 0 |
| [kirimasim-tests `78729ea`](https://github.com/kurochan001/kirimasim-tests/tree/78729ead83ab313204125015210520e966deca44) | 23,304 ファイルのうち 19,988 ファイル | 0 | 0 | 6 |

公開設計の 3 箇所は、上の表に含まれます。ほかのモジュールから使われ、パラメーターが上書きされる箇所は、上書きした側で数えます。kirimasim-tests の 6 箇所は 4 ファイルにあり、どれも X の桁の扱いそのものを試すテストです。

公開設計は、ほかの IP がないとエラーになるファイルを除いて解析しました。kirimasim-tests は 1 ファイルずつ解析しています。未完了の 3,316 ファイルには、エラーを期待するテストを含みます。

公開設計の内訳は、Ibex、common_cells、axi、CVA6、verilog-axi、verilog-ethernet、CV32E40P、verilog-pcie、verilog-uart、verilog-i2c、SERV、DarkRISCV、biRISC-V、secworks の aes・sha256・chacha、Corundum、Snitch、VeeR EL2、PicoRV32 です。

### 見直した既存の規則

| 規則 | 変更 | 確認した結果 |
|---|---|---|
| [`KL-UVM-006`](rules/guide/KL-UVM-006.md) | アイテムと確かめた分岐を除く | [kirimasim-uvm-tests `801e229`](https://github.com/kurochan001/kirimasim-uvm-tests/tree/801e229d38be1baf1316bdf72c49604f139ee6c3) でアイテムやシーケンスを送る 233 ファイルのうち、解析が完了した 223 ファイルで誤検出が 10 件から 0 件。ライブラリは [Accellera UVM 2020.3.1](https://github.com/accellera-official/uvm-core/tree/78c06547a2a0a29b3dc9dcafae62b75b2ff61544) |
| [`KL-SVA-009`](rules/guide/KL-SVA-009.md)、[`KL-SVA-008`](rules/guide/KL-SVA-008.md) | `##[+]`、`##[*]`、`a[+]` を追加 | 上の 2 つの対象に該当する形がなく、指摘は変わらない。回帰試験だけで確認 |
| [`KL-SVA-017`](rules/guide/KL-SVA-017.md) | 定数の 0 か 1 との比較を追加 | 同上 |

`KL-UVM-006` の 10 件は、子シーケンスを渡した `` `uvm_do ``、`` `uvm_send ``、`` `uvm_rand_send `` の 5 つのテストにありました。これらのマクロの展開では、slang が `slang/dynamic-cast-const` を 1 件ずつ報告します。この指摘は変わりません。

**既存の検査への影響**　追加前からあるすべての `--check` の検査を有効にし、`3e0ab19` と JSON の指摘を比べました。`KL-TB-008` だけは除いています。公開設計の 36 回の解析で 17,937 件、kirimasim-tests からパス順で 6 件に 1 件を選んだ 3,884 ファイルの 7,768 回の解析で 42,651 件が一致し、差はありませんでした。

**CTest**　slang-tidy 付きの通常版と、slang-tidy なしで CLI と slang の両方に ASan と UBSan を適用した版を、`KL_FULL_MATRIX=1` で実行しました。どちらも 104 スイートすべて合格しました。SARIF 2.1.0 の公式スキーマとの照合と、macOS と x86-64 での実行は、この測定に含みません。

**取り込み前のレビュー**　自作の例で見つけた 2 つの問題を直しました。`KL-RTL-070` は、`int'(~cnt) > 0` のような符号付きの大小比較で、逆の結果を表示していました。`KL-RTL-071` は、`W < 32 && …` の条件により計算されない定数も指摘していました。上の測定はこの修正の前に行いました。

**取り込み後の修正**　レビューで残した見逃しと誤検出を直しました。

| 規則 | 直した点 |
|---|---|
| `KL-RTL-070` | `~(en ? cnt : b) == 0` のように `?:` を通る値と、`~cnt == N - 1` のように相手が定数の計算式になる比較を見逃していた |
| `KL-UVM-006` | `if (child != null && child.is_item())` のように条件を組み合わせた分岐を誤って指摘していた |
| `KL-SVA-017` | 符号付き 1 ビットのリセットで、`srst_n == 1'sb1` や `srst_n != 0` などの比較を見逃していた |

ランダムに作った式を slang の定数関数で全入力について計算し、規則の判定と比べました。`KL-RTL-070` は 21,200 式のうち 2,699 式を指摘し、比較の結果はすべて正しい値でした。`KL-SVA-017` は 47,200 条件のすべてで、指摘の有無とリセットの極性が一致しました。kirimasim-uvm-tests から選び、実際の UVM ライブラリで解析が完了した 51 ファイルでは、`KL-UVM-006` の指摘は 0 件のままです。ほかの検査の指摘は、2,118 回の解析で変わりませんでした。

**未確認の点**　`KL-TB-055` が実案件のアサーションで何件の誤りを見つけるかは測定していません。`KL-RTL-071` は、32 ビットの符号なし信号との比較だけに使う定数も指摘します。その場合は結果が正しいことがあります。

**再現手順**　ビルド後、回帰試験と、[verilog-ethernet `77320a9`](https://github.com/alexforencich/verilog-ethernet/tree/77320a9471d19c7dd383914bc049e02d9f4f1ffb) の 2 箇所を確認します。

```sh
ctest --test-dir build -R '^constant_' --output-on-failure
build/kirima-lint --check KL-RTL-070 --lang ja ../verilog-ethernet/rtl/ptp_clock_cdc.v
build/kirima-lint --check KL-RTL-071 --lang ja --top arp ../verilog-ethernet/rtl/arp.v \
  ../verilog-ethernet/rtl/arp_cache.v ../verilog-ethernet/rtl/arp_eth_rx.v \
  ../verilog-ethernet/rtl/arp_eth_tx.v ../verilog-ethernet/rtl/lfsr.v
```

指摘の量と既存の検査を調べたスクリプトは、リポジトリに含めていません。
