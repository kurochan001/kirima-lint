# kirima-lint 開発計画

[English](PLAN.md) · [README](../README.ja.md)

**初案 0.1 ｜ 2026-12-30 ｜ P0 仕様検討中**

kirima-lint は、合成を想定した Verilog / SystemVerilog RTL と、検証用 SystemVerilog を対象にした静的検査ツールです。コンパイルが通る記述でも、実際の意味が書き手の意図と食い違いやすい箇所を、実行前に知らせます。

この文書は開発の提案です。以下のコマンド、診断 ID、出力形式、連携機能は設計例で、実行できるリリースはまだありません。P0 で診断の意味を決め、最初の試作では RTL とテストベンチの両方から一例ずつ、入力から診断までを通します。

## 1. 誰に何を伝えるか

| 対象 | 確認したいこと | 診断に添える根拠 |
|---|---|---|
| RTL 設計者 | 合成対象の範囲に対象外の構文が入っていないか。符号、幅、接続、リセットに見落としがないか | 宣言と式の実効型、パラメータ展開後の幅、対象のインスタンスと構成 |
| 検証担当者 | 失敗を見逃す比較、無効化で消える刺激、意図と違う制約、設定取得の失敗がないか | 検査が働かない入力例、名前の解決先、戻り値の使い方 |
| レビュー担当者・AI | 変更で新しく生じた指摘はどれか。何が未検査か | 安定した ID、関連位置、判断理由、例外、対処後に確かめるテスト |

**合成可能性の扱い**　規格上の誤り、指定した合成方針に反する構文、合法だが注意が必要な記述、スタイルを区別します。合成対象の中でも ASIC・FPGA や使用ツールで扱いが異なるため、対象方針と根拠を表示します。警告ゼロから合成成功や機能の正しさは判断できません。

**範囲外**　初期版は合成器、シミュレータ、CDC/RDC 解析、タイミング解析、フォーマル証明を実装しません。実際に比較が何回走ったか、アサーションの前件が成立したか、未達点が到達不能かは、実行や証明の結果で確かめます。ファイルの自動書き換え、根拠なしの一括抑制、外部 AI へのソース送信も初期版の対象外です。

## 2. 最初に試す四つの診断

それぞれに、検出する例、警告を出さない対照例、意図に応じた対処を用意します。ここでの修正例は選択肢です。設計意図を確かめてから採用します。

### KL-RTL-001　符号付きデータを部分選択してから算術右シフトする

```systemverilog
module shift_example(input logic signed [15:0] sample,
                     output logic [7:0] a,
                     output logic signed [7:0] b);
  assign a = sample[7:0] >>> 1;
  assign b = $signed(sample[7:0]) >>> 1;
endmodule
```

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

最初はエラー報告を直接制御する比較に限定します。2 値だけの比較や、既に未知値を検査したことが確認できる経路は除きます。RTL のすべての `!=` を変更する提案はしません。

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

| 例 | 観測した警告 | kirima-lint で試すこと |
|---|---|---|
| RTL のシフト | `unsigned-arith-shift` が 1 件 | 元の宣言をたどり、部分選択による符号の変化を説明 |
| 4 値の比較 | 0 件 | エラー報告を回避する具体的な入力を提示 |
| 即時アサーション | 0 件 | 式の評価に乱数生成が依存していることを提示 |
| インライン制約 | `addr == addr` の両辺に `randomize-var-shadow` が計 2 件。対照例では 0 件 | 両辺と外側の宣言位置を残し、一つの制約に対する指摘に集約 |

この結果は試作の優先順位を決めるための予備調査です。slang-tidy の実行やシミュレーションは含みません。採用する slang の版とオプションを固定した後、同じ例で再確認します。

## 3. 構成と既存ツールの使い分け

```mermaid
flowchart TD
    I["ソース・ファイルリスト・構成"] --> S["slang で構文解析・型検査・階層展開"]
    S --> D["コンパイラ診断"]
    S --> K["kirima-lint の独自検査"]
    I --> T["同じ構成で slang-tidy を実行（任意）"]
    D --> M["発生元・関連位置を保って診断を統合"]
    K --> M
    T --> M
    M --> P["プロファイル・既知指摘・除外を適用"]
    P --> O["端末・JSON・SARIF"]
    O --> V["VS Code・回帰・実行 DB・AI レビュー"]
```

- 初期候補は C++ と CMake、[slang のライブラリ](https://sv-lang.com/) です。構文木で記述位置とマクロ展開元を追い、型・名前・パラメータ・階層は意味解析後の AST で判定します。Python はテストと集計に使う案です。Linux x86-64 と macOS arm64 で最小構成を試し、WSL2 でも手順を確認します。
- [kirimasim の固定版](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/cmake/Dependencies.cmake#L32-L45) と同じ slang `9ab65473` を最初の比較候補とします。依存先の確定は P1 で行います。kirimasim のビルドは `SLANG_INCLUDE_TOOLS` を無効にするため、`slang-tidy` の存在を仮定しません。kirimasim 実行ファイルへの依存は設けません。
- [slang の診断一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt) と [slang-tidy の検査一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59) を棚卸しします。既存診断の有効条件と既定値は、固定版の実行結果で確認します。
- 原因が同じと確認できたときだけ、規則の対応表、構成、対象式、位置を使って一件にまとめます。元の検査名、原文、発生元を保持します。同じ行でも違う式や別の原因は残します。解析が不完全なときは、実行できなかった検査と理由を記録します。

## 4. ルール候補と適用範囲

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

## 5. 利用方法と診断の仕様案

### 入力とプロファイル

プロジェクトごとにソース順、コンパイル単位、言語版、トップ、インクルード検索順、マクロ、パラメータ、ライブラリを固定します。同じファイルでも構成が異なる場合は別の解析として記録します。対象とする言語は SystemVerilog（IEEE 1800-2023 を基準）と Verilog RTL です。UVM の初期評価には Accellera UVM 2020.3.2 を使う案です。

| プロファイル | 検査対象 | 既定の扱い |
|---|---|---|
| `rtl` | 合成対象のモジュールとその接続 | 合成方針、データ幅、符号、組み合わせ・順序回路を検査 |
| `tb` | テストベンチ、クラス、制約、UVM、SVA、カバレッジ | 検証の失敗を隠す記述を優先。合成制約を適用しない |
| `mixed` | DUT と検証環境を同時に展開した構成 | 設定で RTL、TB、共有、外部の範囲を指定。未分類は明示し、共通検査に限定 |

スタイル検査は明示的に有効にします。外部ライブラリは名前解決に使い、内部の注意は既定で集計を分けます。読み込みエラーは隠しません。マクロは呼び出し元を主位置、定義元を関連位置として示します。

```bash
# Proposed CLI. These commands are not yet available.
kirima-lint --profile rtl --top fifo -f rtl.f
kirima-lint --profile tb --top tb_top -f tb.f --lang ja --format json
kirima-lint --profile mixed --config lint.toml --baseline baseline.json --format sarif
```

### 出力例

```text
tb/check.sv:18:9: warning [KL-TB-001] X/Z を含む比較で不一致を見逃す可能性があります。
  根拠  got は 4 値です。比較結果が X のとき、if のエラー処理には入りません。
  確認  X/Z を禁止しますか。同じ X/Z は一致としますか。
```

```json
{
  "schema": "kirima-lint.report/1",
  "profile": "tb",
  "complete": true,
  "clean": false,
  "gate": "fail",
  "findings": [
    {
      "ruleId": "KL-TB-001",
      "origin": "kirima-lint",
      "severity": "warning",
      "confidence": "high",
      "location": { "path": "tb/check.sv", "line": 18, "column": 9 },
      "message": "A four-state comparison may miss a mismatch.",
      "evidence": { "operator": "!=", "operand": "got", "fourState": true },
      "status": "new"
    }
  ]
}
```

- ID は `KL-分野-連番` とし、廃止した番号を再利用しません。規則ごとに適用条件、例外、検出例、対照例、修正の副作用、参照規格の版と確認済みの節番号を記録します。プロジェクト固有の規約はその出典を示します。
- 重大度は `error`、`warning`、`advice` の三段階、確信度は `high`、`medium`、`low` の三段階を提案します。確信度は検出条件の裏取りの強さです。意図や実害を予測する確率とは区別します。日英で ID と判定を共通にし、根拠・関連位置・確認手順を保持します。
- JSON にはツール版、ルールセット版、構成、入力の識別情報、検査範囲、未実行理由、発生元の ID も含めます。上は抜粋です。JSON や SARIF を標準出力へ出すときは、進捗を標準エラーへ分けます。SARIF は 2.1.0 への変換を検証します。

### 既知の指摘・除外・終了コード

[ハンドブックの指摘管理](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/docs/method/lint-and-waivers.ja.md) に合わせ、未解決で把握済みの `known-debt` と、理由を確認して限定的に除外した `waived` を分けます。

1. 初回は全件を表示し、baseline 候補を別に出力します。採用はレビュー後です。差分検査でも対象構成を解析し、依存先の変更による新規指摘を拾います。
2. 指摘の照合には ID、構成、相対パス、宣言・式の特徴を使います。行移動だけで新規扱いせず、曖昧な一致は要確認にします。検査の失敗やルールの無効化で消えた指摘は解消扱いにしません。
3. 除外には規則、対象、理由、確認者、期限または再審査条件を要求します。期限切れ・対象変更・未使用の除外を報告し、ソース側から構文エラーや解析失敗を抑制できないようにします。
4. `complete` は要求した解析の完了、`clean` は解析完了かつ除外前の指摘ゼロ、`gate` は採用方針による合否です。差分で合格でも `clean: false` はあり得ます。既定では新規の `warning` 以上で不合格、`advice` は通知だけとします。

終了コード案は 0 が合格、1 が検査完了・方針上の不合格、2 が設定・入力・構文・展開の問題による未完了、3 が内部エラーまたは要求した外部検査の実行失敗です。複数該当時は 3、2、1、0 の順で優先します。未完了を警告ゼロとして扱いません。

## 6. ロードマップ

日程よりも各段階の完了条件を優先します。P0 の着手点はこの文書です。P1 以降は未着手です。

| 段階 | 成果物 | 次へ進む条件 |
|---|---|---|
| P0　仕様 | 対象言語、プロファイル、規則台帳、出力スキーマ、終了コードの初案 | 4 例の検出・非検出条件と既存診断との対応をレビューし、実装範囲を確定 |
| P1　解析基盤 | slang の固定、CLI、ファイルリスト、診断統合、テキスト・JSON、CI | 小さな RTL と TB を解析。構文エラー・未解決トップ・外部検査の失敗を正しく区別。型と位置を日英で再現 |
| P2　RTL・合成 | `KL-RTL-001`、接続・幅・符号・ラッチ、合成方針、tidy 連携の試作 | パラメータ違い、意図した例外、同じ原因の重複を含む対照試験と教材の RTL を確認 |
| P3　TB・ランダム | `KL-TB-001`、`KL-RAND-001`、`KL-RAND-002`、書式、抑制と差分検査 | 4 例すべての検出・非検出、マクロ位置、除外失効、部分失敗を CI で確認。最初の利用者向け試用版の候補 |
| P4　UVM・SVA・カバレッジ | 型を解決した UVM 検査、サンプリングと履歴の注意、測定対象の確認 | UVM テンプレートと DDR の固定版を解析し、ルールごとに誤検出・未対応構文・例外を公開可能な範囲で整理 |
| P5　外部連携 | JSON 互換性試験、SARIF、VS Code、regress、kirima-db への受け渡し | サンプルを実際の読み手で確認。未対応版・欠落・破損時に正常と表示しない。kirima-meta 登録を別途判断 |
| P6　AI 支援 | 根拠、関連位置、確認手順、修正候補を限定したレビュー用出力 | AI なしでも同一入力の診断と合否が一致。隠した事例で誤修正、検査の弱体化、判断保留を評価 |
| P7　高度解析 | データフロー、複数プロセスの競合、リセットや objection の経路解析を試作 | 最小例・反例で判定根拠と限界を示し、解析時間・メモリ・誤検出を計測。実験規則は既定で無効 |

### 最初の実装単位

- P0 で `docs/rules/` の規則票、`schemas/` の JSON 定義、`tests/cases/` の期待値の構成を決めます。各規則に検出例・非検出例・境界例を最低一つずつ用意します。
- P1 の最小試作は `KL-RTL-001` と `KL-TB-001` です。前者で既存診断の補足、後者で独自の検査を試し、同じ出力形式に通します。P2 と P3 でそれぞれの規則を本格化します。
- 小さな例をローカルで再現できてから外部案件に広げます。試験に必要な UVM や設計は取得元と版を記録し、外部プロジェクトのソースを無断で取り込みません。

## 7. 評価用の事例と合格条件

| 入力・根拠 | 評価する内容 |
|---|---|
| [ハンドブックの RTL lint 演習](https://github.com/kurochan001/lsi-verification-handbook/blob/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/README.ja.md) | 幅、ラッチ、暗黙ネット、未接続の例で既存ツールと比較。警告名の一致だけで正誤を決めない |
| [kirimasim-tests #174](https://github.com/kurochan001/kirimasim-tests/issues/174) | 連想配列の `exists()` の戻り値を `%b` で表示する幅。1 桁を求めるなら `%0b` を候補とし、固定幅が必要なケースを区別 |
| [kirimasim-tests #176](https://github.com/kurochan001/kirimasim-tests/issues/176) | 長さが異なる文字列リテラルを条件演算子で選び `%s` で表示する例と、測定処理自身がカバレッジを変え得る例を別の規則として検討 |
| [UVM の呼び出し側](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_random_seq.svh#L22) と [基底クラス](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/tb/agents/apb/apb_base_seq.svh#L10-L13) | `must(tr.randomize() with {...})` の戻り値はラッパー内で確認済み。単純な結果破棄として報告しない |
| [DDR の幅拡張の記録](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22) | 幅拡張 15 件を同じ原因でも追える形にし、機能不良と断定しない |
| [比較を行わなかったテスト](https://github.com/kurochan001/kirimasim-uvm-template/blob/acbef59ddd4769abb7bdedf8687a0715ff66a409/docs/notes/m9-reader-test.ja.md#L59) | 比較件数の確認漏れを静的な候補にする。実行時の比較ゼロは別の証拠として扱う |

これらは評価候補です。kirima-lint の検出実績はまだありません。

- **規則単位**　正解が決まった小規模テストは ID、位置、原因、重大度、件数を照合します。意図した警告の欠落、余分な警告、重複、誤った関連位置を失敗とします。テストの期待値変更と検査実装の変更は分けてレビューします。
- **実案件**　固定したリビジョン、トップ、定義、ツール版ごとに、解析完了率、真の指摘、誤検出、保留、実行時間、最大メモリを記録します。適合率はレビュー済みで判定が確定した指摘、検出率は該当する既知故障を分母にします。未確認数、対象外の理由、母数ゼロも明示します。
- **差分**　行移動、同一行の複数指摘、複数インスタンス、マクロ、設定変更、壊れた報告を含めて試験します。新規指摘を増やさずに診断を失う変更も、既知故障の再検出で捉えます。

## 8. kirima シリーズとの連携案

| 連携先 | kirima-lint が提供するもの | 境界 |
|---|---|---|
| kirimasim / slang | 再現用の入力構成、元の診断 ID、位置 | シミュレーション成功・失敗の判定は変更しない |
| kirimasim-vscode | 診断範囲、関連宣言、説明、対処候補 | 既存の言語診断と重複させず、修正は利用者が選択 |
| kirimasim-regress | 実行前の静的検査、対象構成、差分、終了状態 | lint による実行見送りを DUT の失敗と分ける |
| kirima-db | 設計版・構成と診断を対応付ける参照 | 同じ位置の警告を実行時エラーの原因と断定しない |
| kirimasim-formal 系 / kirimasim-unr | 前件や未達候補の位置、仮定、対象構成 | 証明や除外の承認は各ツールと担当者に委ねる |
| kirima-meta | バージョン、最小検査、互換性確認の手順 | 管理対象への追加と baseline の記録は別作業 |

AI レビューには必要最小限の情報を渡し、診断、原因仮説、確認結果を分けます。修正を採るときは、同一構成での再 lint と対象の動作試験を行います。期待値の緩和や除外の追加だけで合格した変更を区別します。

## 9. P0 で決めること

kirima-lint の[ライセンス](../LICENSE)は [kirimasim](https://github.com/kurochan001/kirimasim/blob/b6266ce0efeab76d9b72bb57dc85636b1f67a782/LICENSE) と同じ `Apache-2.0 WITH LLVM-exception` に決定しました。

### 未決定事項

- 対象言語の版、合成方針、RTL と TB が混在するファイルの指定方法。
- slang の版の選定基準、slang-tidy の呼び出し方と結果取得方法、対応 OS、配布条件と依存ライブラリのライセンス対応。
- 既定で有効な規則、重大度、CI を止めるしきい値、除外を承認する手順。
- スキーマの互換性、ファイル位置の単位、実案件で許容できる誤検出と処理時間。

実装を始める前に、決定した項目と保留した項目をここに記録します。
