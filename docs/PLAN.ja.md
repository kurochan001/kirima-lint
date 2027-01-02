# kirima-lint 開発計画

[English](PLAN.md) · [README](../README.ja.md)

**開発版 `0.1.0-dev` · 2027-01-02 · [掲載例の検証結果](EVALUATION.ja.md#guide-checks)**

kirima-lint は合成用の Verilog / SystemVerilog RTL と検証用 SystemVerilog を検査します。コンパイルが通っても設計やテストの意図と食い違う記述を、実行前に指摘します。[ビルドと実行](../README.ja.md)と[規則票](rules/README.ja.md)に実装範囲をまとめています。

<a name="prototype-status"></a>

## 現在地と次の確認

[全 206 規則](rules/guide/README.md#families)の内訳は既定 8 件、選択式 195 件、合成方針 3 件です。[設定例 38 件](CONFIG.ja.md#check-sets)と[掲載例の再現結果](EVALUATION.ja.md#guide-checks)を確認できます。

**RTL の検出範囲の拡張**　[Issue #1 の評価](https://github.com/kurochan001/kirima-lint/issues/1)で見逃した 2 形式に [Issue #2](https://github.com/kurochan001/kirima-lint/issues/2) で対応しました。[同一ブロックで別の値も更新するバス転送](rules/guide/KL-RTL-017.md)と、[片側にマスクを通した後の再収束](rules/guide/KL-RTL-020.md)を検出します。両側にマスクがある合流や条件付きの取り込みは対象外です。

| 段階 | このリポジトリで試せるもの | 次の確認 |
|---|---|---|
| P0〜P3 | [既定の 8 規則と合成方針](rules/README.ja.md#rule-index)、[優先 11 項目の判定](PITFALLS.ja.md)、[構成の固定](CONFIG.ja.md)、[既知の指摘と期限付き除外](POLICY.ja.md) | 試用版に向けて各 OS の CI と、識別子変更前に作成した登録の対応を確認 |
| P1〜P5 のエディター連携 | [日英の保存例とプレビュー](EDITOR.ja.md)、[SARIF とエディターの位置を比較する 720 ケース](SARIF.ja.md) | [VS Code との共通試験](#vscode-plan)で実際の強調表示、宣言への移動、修正の取消と再検査を確認 |
| P4 | UVM・SVA・カバレッジ・AMS の用途別検査、[評価資料](EVALUATION.ja.md#guide-checks) | 固定した案件と自作例の結果を分けて精度を確認。対象版に依存する助言は個別に選択し、検査計画 29 の汎用化は保留 |
| P5〜P6 | [回帰試験前の lint 判定](GATE.ja.md)、[1 件ごとのレビュー](REVIEW.ja.md) | regress と kirima-db での取り込み、独立した事例での修正候補の評価 |
| P7 | 複数プロセス間の受け渡し、リセット、代入前の読み出し、objection の実験規則 4 件 | 既定では無効。自然に発生した指摘で検出精度を評価 |

第 6 節の完了条件は今後の判断基準です。試作を確認した段階と、外部ツールでの連携確認を分けて記録します。

## 1. 誰に何を伝えるか

| 対象 | 確認したいこと | 診断に添える根拠 |
|---|---|---|
| RTL 設計者 | 合成対象の範囲に対象外の構文が入っていないか。符号、幅、接続、リセットに見落としがないか | 宣言と式の実効型、パラメータ展開後の幅、対象のインスタンスと構成 |
| 検証担当者 | 失敗を見逃す比較、無効化で消える刺激、意図と違う制約、設定取得の失敗がないか | 検査が働かない入力例、名前の解決先、戻り値の使い方 |
| レビュー担当者・AI | 変更で新しく生じた指摘はどれか。何が未検査か | 安定した ID、関連位置、判断理由、例外、対処後に確かめるテスト |

**合成可能性の扱い**　規格上の誤り、指定した合成方針に反する構文、合法だが注意が必要な記述、スタイルを区別します。合成対象の中でも ASIC・FPGA や使用ツールで扱いが異なるため、対象方針と根拠を表示します。警告ゼロから合成成功や機能の正しさは判断できません。

**範囲外**　初期版は合成器、シミュレータ、網羅的な CDC/RDC 解析、タイミング解析、フォーマル証明を実装しません。実際に比較が何回走ったか、アサーションの前件が成立したか、未達点が到達不能かは、実行や証明の結果で確かめます。ファイルの自動書き換え、根拠なしの一括抑制、外部 AI へのソース送信も初期版の対象外です。

## 2. 最初に試す四つの診断

[テスト用の入力と対照例](../tests/cases/rules.json)で、各規則の検出条件を確認できます。修正方法は設計やテストの意図に合わせて選びます。

### KL-RTL-001　符号付きデータを部分選択してから算術右シフトする

```systemverilog
module shift_example(input logic signed [15:0] sample,
                     output logic [7:0] a,
                     output logic signed [7:0] b);
  assign a = sample[7:0] >>> 1;
  assign b = $signed(sample[7:0]) >>> 1;
endmodule
```

![同じ 8'h80 を右シフトしても、部分選択のままなら 8'h40、先に符号付きに変換すれば 8'hc0 になります。](images/signed-shift.ja.svg)

部分選択の結果は符号なしです。下位 8 ビットが `8'h80` の場合、`a` は `8'h40`、`b` は `8'hc0` です。下位 8 ビットを符号付き数として扱うならシフト**前**に変換します。ゼロ埋めの意図なら `>>` が明確です。16 ビット全体をシフトする意図なら、選択位置そのものを見直します。

`slang` の `unsigned-arith-shift` と同じ演算を検出した場合は一件にまとめ、どこで符号が変わったかを補足します。

### KL-TB-001　4 値の不一致を見逃し得る比較

```systemverilog
module check_example;
  task automatic check(input logic [7:0] got, exp);
    if (got != exp) $error("mismatch");
  endtask

  task automatic check_known(input logic [7:0] got, exp);
    if ($isunknown({got, exp}) || (got !== exp)) $error("bad data");
  endtask
endmodule
```

`got = 8'b0000_000x`、`exp = 8'b0000_0000` では、上の `!=` の結果が X となり、エラー報告に入りません。X/Z を常に異常とするなら下の例のように明示します。同じ位置の X/Z 同士を一致とするなら `!==` だけで足ります。マスク対象があるときは比較対象のビットを先に決めます。

この規則は、`!=` が `if` の条件全体で、真のときに直接 `$error` または `$fatal` を呼ぶ記述を対象にします。両辺とも 2 値の場合や、両辺に未知値がないと確認できる経路は除きます。[ガード条件の扱い](rules/README.ja.md#kl-tb-001)も参照してください。

### KL-RAND-001　乱数生成を即時アサーションの評価に依存させる

```systemverilog
module random_example;
  class item;
    rand bit [7:0] data;
  endclass
  initial begin
    automatic item tr = new();
    assert (tr.randomize());
  end
endmodule
```

アサーション式の評価を省く実行設定では、刺激生成も消えるおそれがあります。乱数生成が必須なら、上の `assert` 文を `if (!tr.randomize()) $fatal(1, "randomize failed");` に置き換えます。失敗時に再試行する仕様なら、その分岐を明記します。式の外で乱数生成し、別に結果を検査する例はこの診断の対象外です。

### KL-RAND-002　インライン制約の同名変数が同じメンバーに解決される

```systemverilog
module constraint_example;
  class item;
    rand bit [7:0] addr;
  endclass
  initial begin
    automatic item tr = new();
    automatic bit [7:0] addr = 8'h42;
    if (!tr.randomize() with { addr == addr; }) $fatal(1, "failed");
    if (!tr.randomize() with { this.addr == local::addr; }) $fatal(1, "failed");
  end
endmodule
```

最初の制約では両辺が `tr.addr` に解決され、呼び出し側の `8'h42` を指定できません。次の制約は `this.addr` で対象のメンバー、`local::addr` で呼び出し側を明示しています。二つの呼び出しは比較用です。文字列の一致だけでは判定せず、両辺のシンボル、外側の同名宣言、宣言位置を確認します。`randomize-var-shadow` や自己比較の診断が同じ原因を指す場合は、両辺の関係が分かるようにまとめます。

### 既存の診断でどこまで分かるか

上の四つのモジュールを `pyslang 12.3.0` の既定設定で一つずつ解析しました。`Compilation` に各構文木を渡し、`getRoot()` の後に `getAllDiagnostics()` を取得した結果です。構文・意味解析のエラーは 0 件でした。

| 例 | pyslang のコンパイル時の警告 | 現在の CLI の結果 |
|---|---|---|
| RTL のシフト | `unsigned-arith-shift` 1 件 | `KL-RTL-001` に統合し、元の宣言と部分選択を示す |
| 4 値の比較 | 0 件 | `KL-TB-001` がエラー報告を見逃す入力例を示す |
| 即時アサーション | 0 件 | `KL-RAND-001` が式の評価に依存する乱数生成を示す |
| インライン制約 | `randomize-var-shadow` 2 件 | 追加解析の `tautological-self-compare` も含む 3 件を `KL-RAND-002` に集約 |

slang `9ab65473` を使う CLI で上の 4 例を個別に再確認しました。シフトは `rtl`、ほかは `tb` を使い、各例とも警告 1 件、終了値 1 です。[回帰試験](../tests/test_cli.py)では統合前の診断と対照例も確認します。

## 3. 構成と既存ツールの使い分け

![入力から slang で型と階層を解決し、kirima-lint と任意の slang-tidy の指摘を整理して判定します。](images/analysis.ja.svg)

- CLI は C++20、CMake、[slang](https://sv-lang.com/) で構成します。構文木で記述位置とマクロ展開元を追い、意味解析後の AST で型・名前・パラメーター・階層を判定します。追加解析で駆動元と制御経路を調べます。Python は試験、集計、報告の照合に使います。
- [kirimasim の固定版](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/cmake/Dependencies.cmake#L32-L45) と同じ slang `9ab65473` を[ビルド設定](../CMakeLists.txt)で指定しています。kirimasim 実行ファイルへの依存はありません。slang-tidy はビルド時に省けます。
- [保存済み報告の照合](EDITOR.ja.md)、[回帰試験前の判定](GATE.ja.md)、[指摘のレビュー](REVIEW.ja.md)には JSON を使います。VS Code、regress、実行 DB との連携案と AI レビューの範囲は第 8 節を参照してください。Linux x86-64、macOS arm64 に加え、WSL2 での手順も確認する予定です。
- [slang の診断一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt) と [slang-tidy の検査一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59) を棚卸しします。既存診断の有効条件と既定値は、固定版の実行結果で確認します。
- 原因が同じと確認できたときだけ、規則の対応表、構成、対象式、位置を使って一件にまとめます。元の検査名、原文、発生元を保持します。同じ行でも違う式や別の原因は残します。解析が不完全なときは、実行できなかった検査と理由を記録します。

## 4. 検査の対象と今後の候補

この表には今後の拡張候補も含みます。現在の 206 規則と有効化の方法は[規則一覧](rules/README.ja.md#rule-index)、事例ごとの検出条件と対照例は[29 項目の検査状況](PITFALLS.ja.md)を参照してください。

[kirimasim-tests 由来の 11 規則](rules/README.ja.md#suite-pitfalls)は個別に選択できます。[RTL の設定例](../examples/rtl-pitfalls.toml)は配列代入と連結内の加算、[TB の設定例](../examples/tb-pitfalls.toml)はプロセス、配列の走査と集約、乱数制約、アサーション、カバレッジを対象とします。[修正前後の比較](EVALUATION.ja.md#suite-pitfalls)に加え、実案件で意図的な記述への指摘を確認してから、既定で有効にするか判断します。

[kirimasim-uvm-tests 由来の 7 規則](rules/README.ja.md#uvm-contracts)も選択式です。ライブラリが診断を出せない場合でも、型、定数、接続方向から判断できる箇所を示します。[実 UVM の再現試験](EVALUATION.ja.md#uvm-contracts)では不正な呼び出しに対する期待どおりのエラーも区別します。ファクトリの最終的な生成型、実行時のハンドル、パッカーの残容量は動的検証で確認します。

[kirimasim-formal-tests 由来の SVA 8 規則](rules/README.ja.md#sva-formal)は、制約間の矛盾とサンプル時点の確認を支援します。[211 入力での比較](EVALUATION.ja.md#sva-formal)に基づき、特定版の `disable iff` に関する助言は一般向け 7 規則と分けました。状態遷移を含む到達性はフォーマル検証で確認します。

[kirimasim-unr 由来の 9 規則](rules/README.ja.md#unr-coverage)で、コードカバレッジと名前付き cover の対応を見直せます。[33 ファイルでの測定](EVALUATION.ja.md#unr-coverage)では、2 値と 4 値の差、時刻内の更新、同じ条件から作った複数の目標を区別しました。到達性の証明と除外の採否は別に扱います。

[DDR の変異試験に基づく 10 規則](rules/README.ja.md#ddr)を追加しました。[変異を 1 件ずつ適用した測定](EVALUATION.ja.md#ddr)では、静的に見つかる記述と、タイミングやイベントの重なりを実行時に検証する項目を区別しています。

[UVM テンプレート由来の 9 規則](rules/README.ja.md#template)を追加し、既存の `KL-RTL-042` をイネーブル付きの自己加算に拡張しました。[検証結果](EVALUATION.ja.md#template)にはアドレス、レジスタ読み出し、カバレッジの集計、DPI-C の互換性を分けて記載しています。

[Kirima UVM の検証由来の 12 規則](rules/README.ja.md#kirima-uvm)を追加しました。設定名、応答、レジスタ操作と記録を検査します。[評価](EVALUATION.ja.md#kirima-uvm)ではライブラリの実行結果と、2 版での静的解析結果を分けました。

[6 リポジトリから得た 11 規則](rules/README.ja.md#series-verification)を追加しました。[評価](EVALUATION.ja.md#series-verification)には修正前後の W2 と、検出条件を一つずつ変えた対照例を収録しています。

[RTL 2 件、TB 5 件、UVM 3 件](rules/README.ja.md#verification)を選択式で追加しました。[評価](EVALUATION.ja.md#verification)では加算器、幅変換、DMA などの修正前後を比較し、実際の UVM パッケージでも検出例と対照例を確認しました。

[検証環境の動作漏れを調べる 6 規則](rules/README.ja.md#runtime)を追加しました。IEEE 1800-2023 の規定と自作の最小例から検出条件を決めています。[評価](EVALUATION.ja.md#runtime)では、実際の検証環境で確認できた規則と、回帰試験だけで確認した規則を分けました。

[RISC-V SoC 由来の 6 規則](rules/README.ja.md#soc)を追加しました。[評価](EVALUATION.ja.md#soc)は CV-X-IF の修正前後、例外入口の単独再現例、割り込みの境界と故障注入用モニタの変異を区別しています。

[LSI 検証手引き由来の 10 規則](rules/README.ja.md#handbook)を追加しました。[評価](EVALUATION.ja.md#handbook)では、修正前後のソースが残る 5 規則と、記録と最小例から条件を決めた 5 規則を分けています。

[言語仕様で決まる値と実行順を調べる 11 規則](rules/README.ja.md#semantics)を追加しました。検出条件は IEEE 1800-2023 の規定と自作の最小例から決めています。[評価](EVALUATION.ja.md#semantics)では、公開テスト群での指摘、検証環境に加えた変異、回帰試験だけで確認した規則を分けました。

[kirimasim-tests の修正履歴とツールの差から得た 11 規則](rules/README.ja.md#suite-findings)を追加しました。[評価](EVALUATION.ja.md#suite-findings)では、修正前のソースで検出できた規則と、変異や最小例だけで確認した規則を分けています。

[UVM ライブラリの動作の違いを調べる 7 規則](rules/README.ja.md#uvm-suite)を追加しました。[評価](EVALUATION.ja.md#uvm-suite)では、3 種類のライブラリでの指摘箇所と、公開テスト結果との対応を記載しています。

[kirimasim の検証と Issue から得た 15 規則](rules/README.ja.md#issues)を追加しました。シミュレータの報告や回帰試験に現れた記述のうち、書く側で直せるものを対象にしています。[評価](EVALUATION.ja.md#issues)では、公開テスト群での指摘、検証環境に加えた変異、回帰試験だけで確認した規則を分けました。

[定数と X で決まってしまう比較の 3 規則](rules/README.ja.md#constant)を追加し、既存の 3 規則の検出条件を直しました。[評価](EVALUATION.ja.md#constant)では、公開コードの実例、公開設計とテスト群での指摘の量、回帰試験だけで確認した点を分けています。

今後の規則候補を探すときは、[本体で解決済みの Bug](https://github.com/kurochan001/kirimasim/issues?q=is%3Aissue%20is%3Aclosed%20label%3Abug) と修正時の回帰テストを照合します。シミュレータ側の不具合を切り分け、記述者が見直せる箇所について既存の slang と kirima-lint の診断を確認します。新しい候補には最小の検出例と、似ていても指摘しない対照例を用意します。

[CDC の同期化経路](rules/README.ja.md#cdc-stages)の 4 検査と、[RTL の更新と条件式](rules/README.ja.md#rtl-behavior)の 6 検査を追加しました。既定の検査項目は変わりません。回帰試験では指摘箇所、対照例、既存警告の統合を検証しています。

P2 で[RTL 設計品質の 4 検査](rules/README.ja.md#rtl-quality)と、[CDC の再収束を調べる 2 検査](rules/README.ja.md#cdc)を選択式で追加しました。マルチビット CDC（`017`）はバスの取り込み、単一信号・複数信号の再収束（`019`・`020`）は同期化後の合流箇所を図示します。

[設計意図を明記した 38 箇所の評価](EVALUATION.ja.md#rtl-review)では要対応の 18 箇所と意図した例外 4 箇所に指摘が出ました。初回に見逃した複数代入ブロック内のバス転送（`017`）と、途中にマスク演算がある再収束（`020`）にも対応済みです。元の公開 2 案件には追加指摘がなく、実案件での精度は未評価です。

| 分野 | 先に試す検査 | 実装方針・誤検出を避ける条件 |
|---|---|---|
| 言語・接続 | 暗黙ネット、幅の縮小・拡張、符号変換、未接続ポート | `implicit-net`、`width-trunc`、`width-expand`、`sign-conversion` などを利用。意図的なオープン、定数、ブラックボックスを区別 |
| RTL | ラッチ推論、多重駆動、組み合わせ回路の代入漏れ、シフト | `inferred-latch` などを利用。意図したラッチ、合法な三態、無効な generate 分岐を区別 |
| 合成方針 | 合成対象プロセス内の遅延制御、動的オブジェクト生成、ファイル入出力 | 対象階層と合成方針を明記。TB 専用、明示した除外範囲を区別。初期値の合成可否を一律に断定しない |
| 記述方針 | `always_ff` 内のブロッキング代入、`always_comb` 内のノンブロッキング代入、`casex` | tidy の `AlwaysFFBlocking`、`AlwaysCombNonBlocking`、`NoCaseX` を候補にする。一時変数やコーディング規約の差を確認 |
| テストベンチ | X/Z を見逃す比較、戻り値の破棄、書式と表示幅の食い違い | エラー処理、実効型、書式引数に限定。表示幅の意図が不明なら注意に留める |
| 制約付きランダム | 即時 assert の副作用、同名変数、乱数生成の失敗処理、分布の重複 | 戻り値の未使用と明示破棄を分ける。`unused-result`、`NoVoidCastOfRandomize`、`DistItemsOverlap` を再利用。ラッパーに結果を渡す場合を区別 |
| UVM | `uvm_config_db::get` や `compare` の結果破棄、objection の対応漏れ候補 | メソッドの宣言元を解決。任意設定や自前の報告処理、別メソッドでの解放を考慮。経路解析が必要な項目は P7 |
| SVA | 初回の `$past` への依存、リセット中の評価、前件が定数になる場合 | クロック・履歴・無効条件を併記。前件未成立や空虚な成功の実績は動的検査へ |
| カバレッジ | 測定コード自身を範囲に含める構成、到達しにくい bin の候補 | 対象階層が解決できた場合に限定。実際のカウントや到達不能は回帰・UNR で判定 |
| データフロー・競合 | 同一イベントでの読み書き、代入前参照、状態の持ち越し | クロックイベントとプロセスの関係、反例候補を表示。解析の境界を超えた経路は未判定とする |

## 5. CLI の使い方と報告形式

### 入力とプロファイル

ソース順、コンパイル単位、トップ、インクルード検索順、マクロ、パラメーターを[設定ファイル](CONFIG.ja.md)で固定できます。言語版の既定は `1800-2023` です。`--std` で `1800-2017` または `1364-2005` に変更できます。[公開 2 案件の試験](EVALUATION.ja.md)には Accellera UVM 2020.3.2 を使っています。

| プロファイル | 既定の検査 | 追加の指定例 |
|---|---|---|
| `rtl`（既定） | 接続・幅・駆動元などの診断と `KL-RTL-001`〜`003` | 合成方針は `--synthesis portable` で有効化 |
| `tb` | 比較・表示書式・乱数生成の検査 | UVM・SVA・カバレッジは `--check` で規則を選択 |
| `mixed` | 共通検査と、入力の分類に応じた RTL・TB の検査 | `--rtl-dir` と `--tb-dir` で対象を分類。共有・外部・未分類には共通検査のみ |

`--external-dir` で外部の指摘を分けて集計します。新規の警告は外部でも合否に影響します。マクロ展開で範囲を特定できないときは `unmappedReason` を確認し、[照合できた関連位置](EDITOR.ja.md)を使います。

```bash
cd tests/editor
../../build/kirima-lint --profile rtl --top shift_example rtl/shift.sv
../../build/kirima-lint --profile tb tb/check.sv --lang ja --format json
../../build/kirima-lint --config project/lint.toml --format sarif
```

<a name="lint-report"></a>

### 出力例

上の 3 コマンドは警告があるため終了値 1 です。2 番目のコマンドは [tb/check.sv](../tests/editor/tb/check.sv) の 3 行目の `got != exp` だけを指摘します。以下は[保存済みの完全な JSON](../tests/editor/tb/report.ja.json)から、表示に使う項目を抜き出したものです。

```json
{
  "schema": "kirima-lint.report/1",
  "profile": "tb",
  "complete": true,
  "clean": false,
  "gate": "fail",
  "exitCode": 1,
  "findings": [
    {
      "ruleId": "KL-TB-001",
      "severity": "warning",
      "summary": "比較結果が X になるとエラーを見逃します。",
      "location": {
        "column": 9,
        "endColumn": 19,
        "endLine": 3,
        "line": 3,
        "path": "tb/check.sv"
      },
      "evidence": {
        "example": {
          "leftValue": "8'b0000000x",
          "lhs": "got",
          "result": "1'bx",
          "rhs": "exp",
          "rightValue": "8'b00000000"
        },
        "fourState": true,
        "leftType": "logic[7:0]",
        "operator": "!=",
        "rightType": "logic[7:0]"
      },
      "status": "new"
    }
  ]
}
```

- ID は `KL-分野-連番` とし、廃止した番号を再利用しません。規則ごとに適用条件、例外、検出例、対照例、修正の副作用、参照規格の版と確認済みの節番号を記録します。プロジェクト固有の規約はその出典を示します。
- 重大度は `error`、`warning`、`advice` です。確信度（`high`、`medium`、`low`）は検出条件の裏付けの強さを表します。実害が生じる確率は示しません。日英で ID・判定・位置を共通にしています。
- [JSON の定義](../schemas/report.schema.json)にはツール版、ルールセット版、構成、入力の識別情報、検査の実行状態も含めます。[SARIF 2.1.0](SARIF.ja.md)との照合も行います。

### エディターで指摘箇所を特定する方法

- `path` は選択したワークスペースフォルダーからの相対パスです。行と UTF-8 のバイト単位の列は 1 から数え、開始位置を含み終了位置を含まない範囲を指定します。タブは 1 バイト、ファイル先頭の UTF-8 BOM は 1 行目の 3 バイト、CRLF は 1 改行として数えます。両端が文字の境界にあることとソースの一致を確認してから、エディター用に UTF-16 の位置へ変換します。
- ヘッダーを含む各入力のバイト列の SHA-256 を `inputs` に記録し、実効構成のハッシュを `configSha256` に記録します。[構成の直列化と照合手順](EDITOR.ja.md)に従い、選択した実行と手元の入力を照合します。
- 構成、入力、範囲のいずれかを照合できなければ、エディターでの強調表示と修正を見送ります。報告には確認用に元の座標と指摘を残します。

### 既知の指摘・除外・終了コード

[ハンドブックの指摘管理](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/docs/method/lint-and-waivers.ja.md) に合わせ、未解決で把握済みの `known-debt` と、理由を確認して限定的に除外した `waived` を分けます。

1. 初回は全件を表示し、baseline 候補を別に出力します。採用はレビュー後です。差分検査でも対象構成を解析し、依存先の変更による新規指摘を拾います。
2. 指摘の照合には ID、構成、相対パス、宣言・式の特徴を使います。行移動だけで新規扱いせず、曖昧な一致は要確認にします。検査の失敗やルールの無効化で消えた指摘は解消扱いにしません。
3. [期限付き除外](POLICY.ja.md)には `ruleId`、`fingerprint`、`reason`、`reviewer`、`expires` が必要です。期限は UTC の指定日を含みます。曖昧な一致は新規のまま残ります。エラーは除外できません。
4. `complete` は要求した解析の完了、`clean` は解析完了かつ除外前の指摘ゼロ、`gate` は採用方針による合否です。差分で合格でも `clean: false` はあり得ます。既定では新規の `warning` 以上で不合格、`advice` は通知だけとします。解析が未完了の報告には `complete: false`、`clean: false`、`gate: "incomplete"` を記録します。

[終了コード](GATE.ja.md)は 0 が合格、1 が検査完了・方針上の不合格、2 が設定・入力・構文・展開の問題による未完了、3 が内部エラーまたは要求した検査の実行失敗です。未完了を警告ゼロとして扱いません。

## 6. ロードマップ

日程よりも各段階の完了条件を優先します。現在の試作はこの計画の一部を実装しています。

| 段階 | 成果物 | 次へ進む条件 |
|---|---|---|
| P0　仕様 | 対象言語、プロファイル、規則台帳、出力スキーマ、終了コードの初案 | 4 例の検出・非検出条件と既存診断との対応をレビューし、実装範囲を確定 |
| P1　解析基盤 | slang の固定、CLI、ファイルリスト、診断統合、テキスト・JSON、CI、[VS Code 連携の試作](#vscode-plan) | 小さな RTL と TB を解析。構文エラー・未解決トップ・外部検査の失敗を正しく区別。型と位置を日英で再現 |
| P2　RTL・合成 | `KL-RTL-001`、接続・幅・符号・ラッチ、合成方針、tidy 連携の試作 | パラメータ違い、意図した例外、同じ原因の重複を含む対照試験と教材の RTL を確認 |
| P3　TB・ランダム | `KL-TB-001`、`KL-RAND-001`、`KL-RAND-002`、書式、抑制と差分検査 | 4 例すべての検出・非検出、マクロ位置、除外失効、部分失敗を CI で確認。最初の利用者向け試用版の候補 |
| P4　UVM・SVA・カバレッジ | 型を解決した UVM 検査、サンプリングと履歴の注意、測定対象の確認 | UVM テンプレートと DDR の固定版を解析し、ルールごとに誤検出・未対応構文・例外を公開可能な範囲で整理 |
| P5　外部連携 | JSON 互換性試験、SARIF、VS Code でのプロジェクト全体の lint、regress・kirima-db 連携 | 実際の読み手でサンプルを確認。未対応版・欠落・破損時に正常と表示しない。kirima-meta のビルドと最小試験を確認 |
| P6　AI 支援 | 根拠、関連位置、確認手順、修正候補を限定したレビュー用出力 | AI なしでも同一入力の診断と合否が一致。隠した事例で誤修正、検査の弱体化、判断保留を評価 |
| P7　高度解析 | データフロー、複数プロセスの競合、リセットや objection の経路解析を試作 | 最小例・反例で判定根拠と限界を示し、解析時間・メモリ・誤検出を計測。実験規則は既定で無効 |

<a name="vscode-plan"></a>

### P1 から始める VS Code 連携

**このリポジトリで確認できる範囲**　[保存済み報告の照合](EDITOR.ja.md)と変更案の表示は CLI と Python だけで試せます。[位置の回帰試験](SARIF.ja.md)は UTF-16 変換と SARIF を照合します。下表の保存時実行や修正の適用は拡張機能側で確認する項目です。

kirima-lint は[報告の形式](#lint-report)と検査例を担当します。エディターの表示、実行、利用者への確認は [kirimasim-vscode の開発計画](https://github.com/kurochan001/kirimasim-vscode/blob/main/docs/lint.ja.md)で扱います。以下の段階は kirima-lint のものです。

| 段階 | 解析側で提供済みのもの | 拡張機能側の確認項目 |
|---|---|---|
| P1 | 第 2 節の RTL とテストベンチの試作例について、範囲、短い警告文、根拠、具体的な値を含む保存済み JSON | 報告を手動で開き、各指摘の波線、行末の要約、ホバーの詳細、問題パネルの項目を確認 |
| P2 | 再現可能な構成と、同じ座標規約で解決先の宣言を示す `relatedLocations` | 保存時の lint を明示的に有効にし、部分選択から `sample` の宣言へ移動。再編集後に届いた古い結果が表示に残らないことを確認 |
| P3 | 各候補の意図と副作用を示す `remedies` と、`new`・`known-debt`・`waived` の区別 | X/Z の扱いを選んでクイック修正をプレビュー。取消なら変更なし、確定なら再検査。把握済みの指摘と除外を区別 |
| P5 | 構成ごとのプロジェクト全体の報告、回帰試験向けに独立した lint の判定 | 複数ファイルで CLI とエディターの結果を照合。解析未完了、方針上の不合格、DUT のテスト失敗を区別 |

**両リポジトリの共通試験**　双方のリビジョンを固定し、P1 の保存例を読み込んだ後、CLI で生成した報告でも同じ手順を試します。`check` の `got != exp` に `KL-TB-001` が 1 件、`a` への代入の `sample[7:0]` に `KL-RTL-001` が 1 件出ることを確認します。対照例の `check_known` と `b` への代入では両規則とも警告を出しません。式の前に日本語と絵文字を含むコメントを入れ、BOM と CRLF を使った場合も、日英で同じ式を各 1 回だけ強調することを確かめます。

### 試用版に向けた確認順

1. [規則の検出例と対照例](../tests/cases/rules.json)、[パラメーターと構成](../tests/test_config.py)、[保存済み報告の照合](../tests/test_saved.py)を両 OS で確認します。古い識別子で登録した指摘は自動で承認せず、変更点をレビューします。
2. [混在構成の例](../tests/editor/project/)を使い、エディターでの指摘位置・修正の取消と、回帰試験側での lint 判定の取り込みを確認します。
3. [公開 2 案件](EVALUATION.ja.md)で未判定の指摘を規則ごとにレビューします。実験規則は実例で精度を評価できるまで選択式とし、環境固有の項目 29 は保留します。外部のソースを取り込む場合は事前に許可を確認します。

## 7. 評価用の事例と合格条件

| 入力・根拠 | 評価する内容 |
|---|---|
| [6 組の比較例と明示破棄の例](PITFALLS.ja.md#小さな例で比較した結果) | 現行 CLI で対照例は全て指摘なし。明示破棄は `--tidy NoVoidCastOfRandomize` で助言 1 件 |
| [ハンドブックの RTL lint 演習](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/README.ja.md) | 幅、ラッチ、暗黙ネット、未接続の例で既存ツールと比較。警告名の一致だけで正誤を決めない |
| [kirimasim-tests #45](https://github.com/kurochan001/kirimasim-tests/issues/45) | `KL-COV-002` が `(1 => 2, 3 => 4)` に 3 サンプル必要な理由を説明。独立した `(1 => 2), (3 => 4)` は指摘しない |
| [kirimasim-tests #120](https://github.com/kurochan001/kirimasim-tests/issues/120) | `KL-TB-010` が静的初期化での `process::self()` と実行中の代入を区別 |
| [kirimasim-tests #165](https://github.com/kurochan001/kirimasim-tests/issues/165) | `KL-SVA-004` が `assert final` の成功時・失敗時の呼び出しとモジュール変数の更新箇所を関連付ける。表示だけの処理は指摘しない |
| [kirimasim-tests #174](https://github.com/kurochan001/kirimasim-tests/issues/174) | `KL-TB-002` が `exists()` の戻り値を `%b` で表示する幅を指摘。1 桁なら `%0b`、固定幅なら必要な桁数を確認 |
| [kirimasim-tests #176](https://github.com/kurochan001/kirimasim-tests/issues/176) | `KL-TB-003` が `%s` に渡す長さの異なる文字列の条件式を検査。トグル数と保存結果の記録が測定に影響し得る場合は `KL-COV-003` が指摘。測定対象を子階層に限定した場合と比較。ステートメントカバレッジは対象外 |
| [UVM の呼び出し側](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_random_seq.svh#L22) と [基底クラス](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_base_seq.svh#L10-L13) | `must(tr.randomize() with {...})` の戻り値はラッパー内で確認済み。単純な結果破棄として報告しない |
| [DDR の幅拡張の記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22) | 幅拡張 15 件を同じ原因でも追える形にし、機能不良と断定しない |
| [比較を行わなかったテスト](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/docs/notes/m9-reader-test.ja.md#L59) | 比較件数の確認漏れを静的な候補にする。実行時の比較ゼロは別の証拠として扱う |

[固定版プロジェクトでの試行](EVALUATION.ja.md)に現行 CLI での再測定結果と未確認事項を記録しました。

- **規則単位**　正解が決まった小規模テストは ID、位置、原因、重大度、件数を照合します。意図した警告の欠落、余分な警告、重複、誤った関連位置を失敗とします。テストの期待値変更と検査実装の変更は分けてレビューします。
- **実案件**　固定したリビジョン、トップ、定義、ツール版ごとに、解析完了率、真の指摘、誤検出、保留、実行時間、最大メモリを記録します。適合率はレビュー済みで判定が確定した指摘、検出率は該当する既知故障を分母にします。未確認数、対象外の理由、母数ゼロも明示します。
- **差分**　行移動、同一行の複数指摘、複数インスタンス、マクロ、設定変更、壊れた報告を含めて試験します。新規指摘を増やさずに診断を失う変更も、既知故障の再検出で捉えます。

## 8. kirima シリーズとの連携案

| 連携先 | kirima-lint が提供するもの | 境界 |
|---|---|---|
| kirimasim / slang | 再現用の入力構成、元の診断 ID、位置 | シミュレーション成功・失敗の判定は変更しない |
| [kirimasim-vscode](#vscode-plan) | 診断範囲、関連宣言、説明、対処候補 | 既存の言語診断と重複させず、修正は利用者が選択 |
| kirimasim-regress | 実行前の静的検査、対象構成、差分、終了状態 | lint による実行見送りを DUT の失敗と分ける |
| kirima-db | 設計版・構成と診断を対応付ける参照 | 同じ位置の警告を実行時エラーの原因と断定しない |
| kirimasim-formal 系 / kirimasim-unr | 前件や未達候補の位置、仮定、対象構成 | 証明や除外の承認は各ツールと担当者に委ねる |
| [kirima-meta](https://github.com/kurochan001/kirima-meta/blob/0d5b9e7b44f2ceba1e527c74fd1367e5205b0d43/manifest.toml#L39-L46) | 管理対象に登録済み | 同版の manifest ではビルドと最小試験は無効。リビジョンの固定と連携試験は今後の作業 |

AI レビューには必要最小限の情報を渡し、診断、原因仮説、確認結果を分けます。修正を採るときは、同一構成での再 lint と対象の動作試験を行います。期待値の緩和や除外の追加だけで合格した変更を区別します。

## 9. 採用した仕様と未決定事項

kirima-lint の[ライセンス](../LICENSE)は [kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/LICENSE) と同じ `Apache-2.0 WITH LLVM-exception` に決定しました。

### 試作で採用した内容

対象言語、既定の検査、合成方針、終了値、位置の単位を[規則票](rules/README.ja.md)に記載しました。slang は `9ab65473` に固定し、slang-tidy は同じ AST に対して明示した検査だけを実行します。新規の警告以上で不合格です。[既知の指摘と期限付き除外](POLICY.ja.md)を区別し、未完了時には照合しません。

[TOML 設定](CONFIG.ja.md)、混在時のディレクトリ分類、[エディター用の報告](EDITOR.ja.md)、[SARIF 出力](SARIF.ja.md)を試作しました。

### 未決定事項

同一ファイル内の分類方法、正式サポートする OS、配布時の依存ライブラリのライセンス対応、除外の承認体制、スキーマの版間互換性、実案件で許容する誤検出と処理時間は今後評価します。
