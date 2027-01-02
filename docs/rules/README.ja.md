# 規則一覧と検出条件

[English](README.md) · [計画](../PLAN.ja.md) · [入力と期待値](../../tests/cases/) · [JSON 定義](../../schemas/report.schema.json)

[オープンソースツールと認められた用途](../OPEN_SOURCE_TOOLS.ja.md)

[全 206 規則の図解ガイド](guide/README.md)で、診断 ID や症状から各規則を引けます。検出例と対照例を比べ、設計意図に合う対応を判断できます。

<a name="rule-index"></a>

## 検査を選ぶ

`0.1.0-dev` の規則 ID は 206 種類です。これに加えて slang の診断と、指定した slang-tidy の結果を報告します。表の範囲は両端を含みます。`--check` には ID を 1 件ずつ指定します。

既定は RTL 3 件と TB 5 件です。合成方針 3 件は一括で有効にします。個別に選択する 195 件のうち、68 件は RTL、127 件は TB に適用します。[設定例 38 件の対応表](../CONFIG.ja.md#check-sets)と[掲載例の検証結果](../EVALUATION.ja.md#guide-checks)も参照してください。

| 検査 | 規則 ID | 有効にする方法 |
|---|---|---|
| [RTL](#rtl-defaults) | `KL-RTL-001`〜`003` | `rtl` で既定 |
| [比較と表示書式](#formats)・[乱数生成](#kl-rand-001) | `KL-TB-001`〜`003`、`KL-RAND-001`〜`002` | `tb` で既定 |
| [合成方針](#rtl-defaults) | `KL-SYNTH-001`〜`003` | RTL で `--synthesis portable` |
| [RTL の追加検査](#rtl-options) | `KL-RTL-004`〜`011` | RTL で `--check` |
| [RTL 設計品質](#rtl-quality) | `KL-RTL-015`〜`018` | RTL で `--check` または [4 件の設定例](../../examples/rtl-quality.toml) |
| [CDC とリコンバージェンス](#cdc) | `KL-RTL-017`（上と共通）、`019`・`020` | RTL で `--check` または [CDC 用の設定例](../../examples/cdc.toml) |
| [CDC の同期化経路](#cdc-stages) | `KL-RTL-021`〜`024` | RTL で `--check` または [同期化経路の設定例](../../examples/cdc-stages.toml) |
| [RTL の更新と条件式](#rtl-behavior) | `KL-RTL-025`〜`030` | RTL で `--check` または [更新と条件式の設定例](../../examples/rtl-behavior.toml) |
| [テストベンチの追加検査](#tb-options) | `KL-TB-004`〜`009` | TB で `--check`。`008` は [`--time-order`](#time-order) が必須 |
| [UVM](#uvm)・[SVA](#sva)・[カバレッジ](#coverage) | `KL-UVM-001`〜`002`、`KL-SVA-001`〜`002`、`KL-COV-001` | TB で `--check` |
| [kirimasim-tests 由来の RTL 検査](#suite-pitfalls) | `KL-RTL-031`〜`032` | RTL で `--check` または [2 規則の設定例](../../examples/rtl-pitfalls.toml) |
| [kirimasim-tests 由来の TB 検査](#suite-pitfalls) | `KL-TB-010`〜`012`、`KL-RAND-003`〜`004`、`KL-SVA-003`〜`004`、`KL-COV-002`〜`003` | TB で `--check` または [9 規則の設定例](../../examples/tb-pitfalls.toml) |
| [UVM の呼び出しと条件式](#uvm-contracts) | `KL-UVM-004`〜`009`、`KL-TB-013` | TB で `--check` または [7 規則の設定例](../../examples/uvm-contracts.toml) |
| [SVA の前提と判定時点](#sva-formal) | `KL-SVA-005`〜`012` | TB の [7 規則の設定例](../../examples/sva-formal.toml)。特定版向け `012` は個別指定 |
| [UNR とカバレッジ](#unr-coverage) | `KL-RTL-033`〜`038`、`KL-COV-004`〜`006` | [RTL 用](../../examples/rtl-unr.toml)・[TB 用](../../examples/tb-unr.toml) または個別の `--check` |
| [DDR の変異試験](#ddr) | `KL-RTL-039`〜`044`、`KL-TB-014`〜`017` | [RTL 用](../../examples/rtl-ddr.toml) · [TB 用](../../examples/tb-ddr.toml) |
| [UVM テンプレート](#template) | `KL-RTL-045`〜`050`、`KL-COV-007`〜`008`、`KL-TB-018` | [RTL](../../examples/rtl-template.toml) · [集計](../../examples/tb-template.toml) · [0.7.4 専用](../../examples/tb-template-074.toml) |
| [Kirima UVM](#kirima-uvm) | `KL-UVM-010`〜`021` | TB の `--check` または [12 規則の設定](../../examples/tb-kirima-uvm.toml) |
| [ビット依存と連続要求](#series-verification) | `KL-RTL-051`〜`052` | [RTL 用](../../examples/rtl-series.toml) |
| [検証条件と実行制御](#series-verification) | `KL-COV-009`〜`010`、`KL-SVA-013`〜`016`、`KL-TB-019`〜`020` | [TB 用](../../examples/tb-series.toml) |
| [検証環境の動作漏れ](#runtime) | `KL-TB-026`〜`028`、`KL-RAND-005`、`KL-SVA-017`、`KL-COV-011` | TB の `--check` または [6 規則の設定例](../../examples/tb-runtime.toml) |
| [AMS ブリッジ](#series-verification) | `KL-AMS-001` | [TB 用、AMS 連携時](../../examples/tb-ams.toml) |
| [桁上がりと高インピーダンス](#verification) | `KL-RTL-053`〜`054` | [RTL 用](../../examples/rtl-verification.toml) |
| [競合・入出力・タイミング・ストリーム・UVM](#verification) | `KL-TB-021`〜`025`、`KL-UVM-022`〜`024` | [TB 用](../../examples/tb-verification.toml) |
| [RISC-V の割り込み](#soc) | `KL-RTL-055`、`KL-RTL-057` | [RTL 用](../../examples/rtl-riscv.toml) |
| [選択回路の非収束](#soc) | `KL-RTL-056` | [kirimasim 0.7.5 VM 用](../../examples/rtl-kirimasim-075.toml) |
| [CV-X-IF とバス監視](#soc) | `KL-TB-029`〜`030`、`KL-SVA-018` | [TB 用](../../examples/tb-riscv.toml) |
| [順序・集計・再評価・リセット](#handbook) | `KL-RTL-058`〜`062` | [RTL 用](../../examples/rtl-handbook.toml) |
| [X と構成変更、リセットの cover](#handbook) | `KL-TB-031`〜`032`、`KL-COV-012` | [TB 用](../../examples/tb-handbook.toml) |
| [ツールが誤るアサーション](#handbook) | `KL-SVA-019`、`KL-SVA-020` | [Verilator 用](../../examples/tb-verilator.toml)、[Yosys 用](../../examples/tb-yosys.toml) |
| [ストリームの配置](#semantics) | `KL-RTL-063` | [RTL 用](../../examples/rtl-semantics.toml) |
| [初期化・更新順・遅延・制約・応答待ち](#semantics) | `KL-TB-033`〜`040`、`KL-RAND-006`、`KL-SVA-021` | [TB 用](../../examples/tb-semantics.toml) |
| [後にある代入、型のないパラメーター、ツールの差](#suite-findings) | `KL-RTL-066`〜`069` | [RTL 用](../../examples/rtl-suite.toml) |
| [終了、見逃し、同期駆動、型変換、ツールの差](#suite-findings) | `KL-TB-047`〜`053` | [TB 用](../../examples/tb-suite.toml) |
| [kirimasim-uvm-tests で見つかった UVM の動作](#uvm-suite) | `KL-TB-054`、`KL-UVM-025`〜`030` | TB の `--check` または [7 規則の設定](../../examples/tb-uvm-suite.toml) |
| [待機中の変化とループ変数](#issues) | `KL-RTL-064`〜`065` | [RTL 用](../../examples/rtl-issues.toml) |
| [引数・メンバー・制約・ビン・パス動作](#issues) | `KL-TB-041`〜`046`、`KL-RAND-007`〜`010`、`KL-COV-013`、`KL-SVA-022`〜`023` | [TB 用](../../examples/tb-issues.toml) |
| [反転する幅と 32 ビットを超える定数](#constant) | `KL-RTL-070`〜`071` | [RTL 用](../../examples/rtl-constant.toml) |
| [`inside` の集合に書いた X](#constant) | `KL-TB-055` | [TB 用](../../examples/tb-constant.toml) |
| [実験中の検査](#experiments) | `KL-RTL-012`〜`014`、`KL-UVM-003` | 対応する RTL または TB で `--check` |

`mixed` では [ディレクトリの分類](../CONFIG.ja.md)に合わせて RTL と TB の検査を併用できます。`--time-order` だけは `tb` 専用です。[検査計画](../PITFALLS.ja.md)の 01〜29 は事例の番号です。一つの規則が複数の事例を扱う場合があります。

## 共通の決定

- 既定の言語は SystemVerilog 2023。Verilog 2005 と SystemVerilog 2017 は明示指定する。既定プロファイルは `rtl`。`tb` では検証用の規則を有効にする。`mixed` の未分類の入力には共通の解析だけを適用する。
- 最初の 4 規則（`KL-RTL-001`、`KL-TB-001`、`KL-RAND-001`、`KL-RAND-002`）は `warning` です。表示書式の `KL-TB-002` と `KL-TB-003` は `advice` です。日英で判定と位置は共通です。行と列は 1 始まりで、列は UTF-8 のバイト数で数えます。範囲の終端を含みません。マクロ引数の位置は[照合できる範囲](../EDITOR.ja.md)だけを示します。
- 新規の warning 以上は不合格。終了値は 0（合格）、1（完了・不合格）、2（設定・入力・構文・展開の失敗）、3（内部エラー・要求した外部検査の失敗）。複数該当時は大きい方を優先する。未完了なら `complete` と `clean` はともに false。
- 各例は独立したトップとして解析する。無関係な診断の追加、位置の変化、検出漏れもテストで確認する。規格節は確認後に追記する。

## KL-RTL-001

[図解・検出例・設計上の判断](guide/KL-RTL-001.md)

符号付きの整数型から部分選択し、符号なしのまま `>>>` の左辺とする場合に部分選択の範囲を示す。宣言と選択の位置を残し、同じ演算の `unsigned-arith-shift` は一つにまとめる。選択後に符号付きへ明示変換した場合と `>>` は除く。元が符号なしなら既存診断だけを残す。下位バイトが 0x80 のとき 0x40 と 0xc0 のどちらを意図したか確認する。

![同じ 8'h80 を右シフトしても、部分選択のままなら 8'h40、先に符号付きに変換すれば 8'hc0 になります。](../images/signed-shift.ja.svg)

[シフトの検出例と対照例](../../tests/editor/rtl/shift.sv)

## KL-TB-001

[図解・検出例・設計上の判断](guide/KL-TB-001.md)

4 値の整数を含む `!=` が `if` の条件全体で、真の分岐が直接 `$error` または `$fatal` を呼ぶ場合に比較を指摘する。2 値同士、`!==`、同じ条件式で未知値を検査する形は対象外。X/Z を禁止するなら両辺を `$isunknown` で調べる。同じ X/Z を一致とするなら `!==` を検討する。直上の分岐で比較する変数の全 4 値ビットが既知と分かる場合も除く。部分選択や、途中に代入が入る場合にはこの除外を適用しない。

直前の文が `if ($isunknown({got, exp})) return;` なら、比較へ進むには両方が既知である必要があります。この形も除外します。間に別の文がある場合、条件の中に代入や増減、効果を確認できない呼び出しがある場合は既知とみなしません。[反例](../../tests/cases/guard_write.sv)では `$isunknown` の後に `ref` 経由で `got` を X に変更するので、続く比較を指摘します。副作用のない独自関数の判定は保留です。

## KL-RAND-001

[図解・検出例・設計上の判断](guide/KL-RAND-001.md)

即時 assert の条件にある組み込みの `randomize()` を指摘する。式の評価を省く設定で刺激が消える可能性を示す。結果を保存してから検査する場合やアクション部だけにある呼び出しは除く。生成失敗時の中断と再試行を区別する。

## KL-RAND-002

[図解・検出例・設計上の判断](guide/KL-RAND-002.md)

インライン制約の等値比較で両辺の名前が同じメンバーを参照し、呼び出し側の同名宣言が隠れた場合を指摘する。両辺の位置、メンバーと外側の宣言を示す。両側の `randomize-var-shadow` をまとめる。明示した `local::` により別の宣言を参照する場合と外側に同名宣言がない場合は対象外。変更後は制約が成立するか再確認する。

<a name="rtl-defaults"></a>

## RTL の優先検査（01〜09）

[検査計画](../PITFALLS.ja.md)の 01〜08 は基本的に固定版 slang の診断を使用します。01・02 は暗黙変換の前後の幅を JSON の `fromWidth`、`toWidth` に保存します。03 は符号の比較・変換、04 は暗黙ネット、05 は出力の未駆動範囲、06 は入力の種別に応じたエラーまたはネットの方向変更、07 は駆動の競合、08 は `always_comb` の代入経路です。05 は RTL で `CheckUnused` と `CheckInstanceDrivers` を併用します。入力変数への不正な代入など、解析を完了できないエラーは終了値 2 です。

`mixed` でも RTL を指定するとインスタンス単位で出力の駆動を調べます。判定先はポート宣言を置いたファイルの分類です。[対照試験](../../tests/test_mixed.py)では `generate` の条件が偽のインスタンスだけに `undriven-port-instance`、一部のビットだけを駆動する RTL に `partially-undriven-port` が出ます。全体で一度も駆動されないポートの `undriven-port` は共通検査に残します。

`instances` には確認できた実際の階層名を記録します。同一箇所のポート幅の警告は変換前後の幅で対応付けます。slang が診断を集約した場合の元の件数（`slangCoalesceCount`）と、解析結果を再利用した階層も含む一覧の長さは異なる場合があります。全インスタンスを復元できない診断もあります。

- **[KL-RTL-002](guide/KL-RTL-002.md)（09）**　モジュール・有効な generate 内の整数変数について、宣言時の信号参照に `static-init-value` があり、初期化以外の駆動が見つからないときに補足します。複数の参照を 1 件にまとめ、元の警告を保持します。定数、ネット、手続き内のローカル変数を除外します。
- **[KL-RTL-003](guide/KL-RTL-003.md)（08）**　`always @*` と `always @(*)` でも、slang のデータフロー解析が代入の不足を示す場合に指摘します。範囲が定数のループは、添字をループの外で宣言していても繰り返しを追います。設計全体で、最初に値を設定する `for` の中でしか使わない添字は、その添字自体を指摘しません。明示的なクロック、既定代入で全経路を覆う場合、`always_latch` は対象外です。
- **合成方針（選択式）**　`--profile rtl --synthesis portable` は RTL プロセス本体の遅延（[`KL-SYNTH-001`](guide/KL-SYNTH-001.md)）、動的配列またはクラスの生成（[`KL-SYNTH-002`](guide/KL-SYNTH-002.md)）、代表的なファイル入出力（[`KL-SYNTH-003`](guide/KL-SYNTH-003.md)）を警告します。イベント制御やメモリ初期化の可否を一律に判断しません。呼び出したタスクの中まで追跡しません。

### 確認した入力

[RTL lint 演習](https://github.com/kurochan001/lsi-verification-handbook/tree/affc0b2ef950b20a3215d2fd6978d7621a86fd2d/examples/local-lint/fixtures)の各ファイルを単独で `--profile rtl` に渡しました。幅の切り捨て、暗黙ネット、ラッチ、未接続の入力ポートを各 1 件検出し、すべて解析完了・終了値 1 でした。ほかの境界例は [RTL 回帰試験](../../tests/test_rtl.py)にあります。

## TB の優先検査（19〜20）

- **19**　裸の `randomize()` は slang の `unused-result`、明示した破棄は選択式の `--tidy NoVoidCastOfRandomize` で区別します。関数に渡した結果を単純な破棄として報告しません。`KL-RAND-002` では両辺の警告に加え、同じ演算の `tautological-self-compare` もまとめます。
- **20**　追加解析の `fork-loop-var` を使います。`join_none` と `join_any` の子プロセスが外側のループ変数を参照する例で確認しました。起動前に自動変数へコピーした例、通常の `join` は[回帰試験](../../tests/test_tb.py)の対照例です。

<a name="formats"></a>

## 比較の入力例と表示書式

`KL-TB-001` は同じ幅（1〜32 ビット）の異なる単純な信号・引数同士なら、比較結果が X になる値の組を `evidence.example` と本文に添えます。既知と分かる側には X を置きません。値の組は演算の説明用です。実際のテストの到達性は別途確認します。

`tb` では `$display`、`$write`、`$fdisplay`、`$fwrite`、`$sformatf` の文字列リテラルを slang の書式解析器に渡します。以下は既定幅のときだけ出る助言です。書式指定子の関連位置は、エスケープや行継続を含む元の表記全体を指します。例えば `\045\142` で書いた `%b` は 8 バイトです。[位置の試験](../../tests/test_editor.py)では引数と書式の両方を照合します。

- **[KL-TB-002](guide/KL-TB-002.md)**　連想配列の `exists()` を直接 `%b` に渡すと、int の全幅で表示されます。1 桁なら `%0b`、固定幅なら必要な幅の明示を検討します。ユーザー定義の同名メソッドと明示的に 1 ビットへ変換した引数は除きます。
- **[KL-TB-003](guide/KL-TB-003.md)**　`%s` に渡す条件演算子で、長さの異なる文字列リテラルが整数扱いで同じ幅にそろう場合に余白の確認を促します。長さを保つなら両分岐で `string` へ変換します。等長、定数で決まる分岐、文字列型は対象外です。

<a name="rtl-options"></a>

## RTL の選択式検査（10〜18）

`--profile rtl --check KL-RTL-004 --check KL-RTL-005` のように指定します。選択した規則は助言を出します。共通の解析で検出した警告やエラーの重大度は変わりません。[回帰試験](../../tests/test_optional.py)で選択前後を比較しています。

| 項目 | 指定 | 適用範囲と除外 |
|---|---|---|
| 10 | [`--check KL-RTL-004`](guide/KL-RTL-004.md) | 初期値を持つ整数変数・出力変数を `always_ff`、`always_comb`、`always_latch` でも駆動した場合に位置を示す。連続代入との競合は元の診断を利用 |
| 11 | [`--check KL-RTL-005`](guide/KL-RTL-005.md) | `always_comb` 先頭の直列な単純代入で、既定代入より前に代入先を右辺で参照。条件分岐や部分代入を越えて推定しない |
| 12 | [`--check KL-RTL-006`](guide/KL-RTL-006.md) | `always_comb` 本体が 1 ビットの 4 値信号で異なる 2 信号を同じ変数に選ぶ `if/else` の場合。X 入力での分岐例を示す |
| 13 | `--tidy NoCaseX` | `casex` を検出。通常の `case` は対象外 |
| 14 | `--tidy AlwaysFFBlocking` | `always_ff` 内のブロッキング代入。プロセス内の一時変数は対象外 |
| 15 | [`--check KL-RTL-007`](guide/KL-RTL-007.md) | ANSI 入力の明示した方向ごとに、種別を省いた宣言と実効種別を表示。種別を継承する後続名はまとめる |
| 16 | [`--check KL-RTL-008`](guide/KL-RTL-008.md) | 同じ幅の単純な packed ベクタ同士の代入で添字の向きが異なる場合。選択、同方向、unpacked 配列を除外 |
| 17 | [`--check KL-RTL-009`](guide/KL-RTL-009.md) | packed 構造体へのビット連結代入で、全幅と要素数が一致してもフィールドと要素の幅がずれる場合。代入パターンを除外 |
| 18 | [`--check KL-RTL-010`](guide/KL-RTL-010.md) | ストリーミング連結に直接含む幅未指定の整数。通常の連結は既定の `unsized-concat` を利用。幅指定済みや `'0` は除外 |

**[KL-RTL-011](guide/KL-RTL-011.md)（比較定数、選択式）**　`--check KL-RTL-011` は等値・不等値・大小比較で、幅を指定した符号なし定数が相手の幅まで暗黙に拡張される箇所を示します。符号付き、X/Z を含む定数、幅未指定、明示変換は除きます。幅が異なるだけで機能不良とは判定しません。[DDR の対照試験](../EVALUATION.ja.md)を参照してください。

<a name="rtl-quality"></a>

## RTL 設計品質（選択式）

[STARC の公開書籍案内](https://www.starc.jp/bookstore/rtldsg/)が紹介するクロック設計、クロック間の信号受け渡し、IP の再利用性を参考にしました。以下の ID、検出条件、診断文、例は kirima-lint 独自のものです。STARC 規格への適合判定は行いません。

[入力例](../../examples/rtl-quality.sv)に対して各規則が助言を 1 件ずつ出します。既存の設定には必要な ID だけを `optionalChecks` に追加できます。`mixed` では `rtlDirs` を指定します。

| 規則 | 入力例の指摘箇所 | レビューで確認すること |
|---|---|---|
| [`KL-RTL-015`](guide/KL-RTL-015.md) | `posedge gated` の `gated` | `clk` が 1 の間に `enable` が立つと、`clk` が変化せずに立ち上がりが生じる。イネーブルや専用セルを使うべきか |
| [`KL-RTL-016`](guide/KL-RTL-016.md) | `posedge rst_n` の `rst_n` | 0 から 1 に変化した直後は `if (!rst_n)` が偽になる。リセットをかけたいエッジと条件が合っているか |
| [`KL-RTL-017`（マルチビット CDC）](#cdc) | `result <= stage` の `stage` | `clk` で更新する 8 ビットを `other_clk` で取り込むときに、全ビットがそろう保証があるか |
| [`KL-RTL-018`](guide/KL-RTL-018.md) | `u_rx(stop, start, accept)` の `stop` | 先頭 2 本は接続先の名前と逆順。意図した配線なら `.start(stop), .stop(start)` と明記するか |

### 検出範囲と対照例

最初の 3 規則はモジュール直下の `always_ff` または `always` と、同じモジュールの信号を調べます。クロックやリセットの名前に依存しません。

- **015**　1 ビットのエッジ式、またはその信号を駆動する 1 段の連続代入（ネット宣言時の代入を含む）を調べます。異なる 1 ビット信号同士のビット論理演算、論理積・論理和、3 信号の条件演算が対象です。`always` ではデータ側を単一のノンブロッキング代入に限定します。単なる配線、反転、定数との演算、専用セル内部は追跡しません。グリッチの発生は判定できません。
- **016**　2 信号のエッジと先頭の `if/else` を照合します。条件は信号そのもの、`!`・`~` による反転、既知の 1 ビット定数との `==`・`!=` が対象です。真側では既知の定数を代入し、偽側では同じ変数の少なくとも一つに別信号を代入する場合に限ります。単純な変数全体へのノンブロッキング代入だけを扱います。同期リセット、複合条件、X/Z の初期値は対象外です。
- **017**　別々のクロック信号で動く 2 プロセスが、同じ幅の 2 ビット以上の値を変数全体に直接ノンブロッキング代入する場合を調べます。同じブロックに別の代入があってもかまいません。毎回必ず実行され、ほかの文が同じ代入先を書かない転送を 1 本ずつ調べます。非同期リセットは、同じ代入先を既知の定数にする形に限ります。1 ビットの同期化、条件付き転送、部分選択は除きます。異なる信号でもクロック源が共通の可能性があります。同期関係や CDC の安全性の証明は行いません。
- **018**　位置指定した同型の入力 2 本で、実際に接続した単純な信号の名前が互いのポート名と一致する場合に、1 組につき 1 件を示します。名前指定、式、インスタンス配列、名前が異なるだけの接続は除きます。

[回帰試験](../../tests/test_quality.py)には検出例と対照例があります。言語上の根拠は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) の 9.2.2.4、9.4.2（順序回路とイベント制御）、10.4.2（ノンブロッキング代入）、23.3.2.1（位置指定の接続）を参照してください。助言の採否は設計の意図に応じて判断します。

<a name="cdc"></a>

## CDC とリコンバージェンス（選択式）

**CDC（Clock Domain Crossing）** は、あるクロックで更新する信号を別のクロックの回路で受け取ることです。クロック同士の位相関係が保証されない場合、受信側のフリップフロップ（FF）が入力の変化とほぼ同時にサンプリングすると、出力が一時的に不安定な状態（メタステーブル状態）になることがあります。受信側の FF を直列につなぐ**同期化回路（synchronizer）** は、初段の出力が安定するための時間を確保します。別々の同期化回路の出力が同じサイクルに変わる保証はありません。

| 規則 | 着目点 | 設計レビューでの問い |
|---|---|---|
| [`KL-RTL-017`](guide/KL-RTL-017.md) | マルチビット CDC（Multi-bit CDC）の直接転送 | 全ビットが同じ時点のデータとして届くか |
| [`KL-RTL-019`](guide/KL-RTL-019.md) | 単一信号の再収束（Single-source reconvergence） | 同じ信号を一度だけ同期化し、受信側で分岐できるか |
| [`KL-RTL-020`](guide/KL-RTL-020.md) | 複数信号の再収束（Multi-source reconvergence） | 受信が 1 サイクルずれても制御条件は正しいか |

[設定例](../../examples/cdc.toml)と[入力例](../../examples/cdc.sv)で 3 件をまとめて試せます。個別に選ぶ場合は、例えば `--check KL-RTL-019` を指定します。

```sh
build/kirima-lint --config examples/cdc.toml --lang ja examples/cdc.sv
```

図の下 2 段は、入力例の同じ `req → a1 → a2` を使っています。もう一方の経路を送信側までたどると、019 では同じ `req`、020 では別の `ok` に行き着きます。

![017 は 8 ビットの直接転送。019 は同じ req を独立した 2 経路で同期化して XOR で合流。020 は req と ok をそれぞれ同期化して AND で合流。](../images/cdc-paths.ja.svg)

### 017　バスを直接取り込む

```text
posedge src_clk           posedge dst_clk
[FF word_in] -- 8 bit --> [FF word_out]
```

`word_in` が `8'h03` から `8'h04` に変わるとき、下位 3 ビットが同時に切り替わります。受信側で新旧のビットが混ざると、例えば `8'h07` を読み取るおそれがあります。これがデータの整合性（coherency）の問題です。送信側がデータを保持する期間や、受信側が値を利用する条件を確認します。検査対象は[直接転送の条件](#rtl-quality)に合う代入です。

### 019　同じ送信元から分岐した経路が合流する

```text
posedge src_clk         posedge dst_clk
[FF req] ---------+---> [FF a1] -> [FF a2] --+
                  |                          +-> [^]
                  +---> [FF b1] -> [FF b2] --+
```

**リコンバージェンス（reconvergence、再収束）** は、別々に同期化した信号を受信側の論理で再び組み合わせることです。上の例では、`req` の変化を `a1` と `b1` が別々のサイクルで取り込むと、`a2 ^ b2` が一時的に 1 になる可能性があります。1 本の同期化出力を分岐した場合、独立した初段がないので `019` は出ません。

### 020　別々の送信元から来た経路が合流する

```text
posedge src_clk         posedge dst_clk
[FF req] -------------> [FF a1] -> [FF a2] --+
                                             +-> [&&]
[FF ok] --------------> [FF c1] -> [FF c2] --+
```

送信側で `(req, ok)` が `(0, 1)` から `(1, 0)` に変わるとします。`req` の変化が先に届くと、受信側では一時的に `(1, 1)` となり、`a2 && c2` が真になり得ます。同じバスの別ビットを個別に同期化して組み合わせる場合も `020` が対象です。送信側で条件を 1 ビットにまとめられるか、受信側で有効な組み合わせを識別できるかを確認します。

### 図の読み方と検出範囲

- テキスト表示の `[FF 名前]` はレジスタ、`[+1 FF]` は省略した中間 1 段、右端の `[^]` や `[&&]` は実際の演算子です。指摘位置は `017` が受信側の代入元、`019`・`020` が合流演算子です。JSON・SARIF では `evidence` にクロックと経路の情報を記録します。
- `019`・`020` は同一モジュール直下の `always_ff` または `always` で、送信元を含め、変数全体へのノンブロッキング代入を追跡します。直列に並べた複数の代入と、既知の定数を設定する単純な非同期リセットに対応します。送信元にはレジスタの固定ビットも使えます。
- 送信側の 2 経路はクロック信号とエッジが一致し、受信側は送信側とは異なる共通のクロック信号で同じエッジを使う必要があります。受信側の各経路は、異なる初段から始まる 2 段以上の 1 ビット FF 列に限ります。出力同士を直接組み合わせるビット論理、`&&`・`||`、比較を調べます。各入力の `!`・`~` による 1 回の反転も扱います。`020` では `(en & a2) && b2` のように、片側だけが 1 ビットのローカル信号で 1 段マスクされた合流も調べます。両側にマスクがある形は、片方を選ぶ回路と区別できないため除きます。
- モジュールをまたぐ経路、送信クロックが不明な外部入力、ベクタ 1 本で表したシフトレジスタ、複雑な組み合わせ回路を経た合流は追跡しません。クロック信号名が異なっても生成元が共通の場合があります。実際の位相関係、メタステーブル状態の発生、転送プロトコルの安全性は判定しません。

[回帰試験](../../tests/test_cdc.py)で検出例と対照例を確認できます。言語上の根拠は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) の 9.2.2.4、9.4.2、10.4.2 です。背景は [University of Washington の講義資料（同期化とデータの整合性）](https://courses.cs.washington.edu/courses/cse371/24sp/lectures/13/EECSE371-Sp24-13-CDC.pdf#page=20)と [Clock Domain Crossing の図 10（再収束）](https://www.eecg.utoronto.ca/~pc/courses/532/2015/handouts/cdc_wp.pdf#page=8)を参照してください。

<a name="cdc-stages"></a>

## CDC の同期化経路（選択式）

[CDC と再収束](#cdc)と同様に送信元と受信先のクロック信号をたどり、同期化の初段付近を調べます。[設定](../../examples/cdc-stages.toml)と[入力例](../../examples/cdc-stages.sv)で、各規則が 1 件ずつ助言を出します。

```sh
build/kirima-lint --config examples/cdc-stages.toml --lang ja examples/cdc-stages.sv
```

| 規則 | 指摘箇所 | 設計レビューでの問い |
|---|---|---|
| [`KL-RTL-021`](guide/KL-RTL-021.md) | 初段 FF のファンアウト（分岐） | 初段の値が安定する前に別々の FF が読むおそれはないか。共通の 2 段目の後で分岐できるか |
| [`KL-RTL-022`](guide/KL-RTL-022.md) | 初段と次段の間の組み合わせ論理 | 初段が安定する時間を確保するため、演算を次段より後に移せるか |
| [`KL-RTL-023`](guide/KL-RTL-023.md) | 初段と次段で逆のクロックエッジ | 立ち上がりから立ち下がりまでの時間は十分か。クロックのデューティ比を考慮したか |
| [`KL-RTL-024`](guide/KL-RTL-024.md) | 受信直前の組み合わせ論理 | 送信側の 2 信号の変化に時間差があるとき、短いパルスを取り込まないか。演算結果を送信側でレジスタに保持できるか |

**021** は受信初段が 1 本です。`019` の図では初段が 2 本あり、分岐する位置が異なります。次段以降で合流するかどうかにかかわらず、同じ初段を同じエッジで直接読む次段 FF が複数あれば、初段ごとに 1 件を示します。

```text
posedge src_clk -> posedge dst_clk
[FF req] -> [FF shared_ff] --+-> [FF copy_a]
                             +-> [FF copy_b]
```

**022** は初段の出力を演算に使い、その結果を同じエッジで次段が取り込む形です。図の `raw & en` が対象で、2 段目の後でイネーブルを使う場合は除きます。

```text
posedge src_clk -> posedge dst_clk
[FF req] -> [FF raw] -> [raw & en] -> [FF filtered]
```

**023** は同じ受信クロックの反対エッジで初段を直接読む場合です。意図した両エッジの設計もあるため、タイミング違反とは断定しません。

```text
posedge src_clk -> posedge dst_clk -> negedge dst_clk
[FF ok] -> [FF rising] -> [FF half_cycle]
```

**024** は送信側の同じクロック・同じエッジで動く異なる 2 本の FF から、演算を経て受信側の 2 段以上の FF に渡る形です。送信側で演算結果をいったんレジスタに格納すると対象外です。

```text
posedge src_clk -> posedge dst_clk
([FF req] && [FF ok]) -> [FF first] -> [FF combined]
```

同一モジュール直下の 1 ビット FF と単純なノンブロッキング代入を追跡します。`021`～`023` の送信元にはレジスタの固定ビットも使えます。`022` と `024` は異なる 1 ビット信号のビット論理演算、`&&`、`||` を直接または 1 段の連続代入を介して認識し、`022` は `!` と `~` も扱います。外部入力のクロック、物理配線、実際の安定時間やグリッチの発生は判定しません。

<a name="rtl-behavior"></a>

## RTL の更新と条件式（選択式）

[設定](../../examples/rtl-behavior.toml)と[入力例](../../examples/rtl-behavior.sv)では、助言 5 件と警告 1 件が出ます。既定の `slang/int-bool-conv` と `028` は同じ位置で一つの警告にまとめ、原文を JSON の `originalDiagnostics` に保存します。例の終了値は選択前後とも 1 です。

```sh
build/kirima-lint --config examples/rtl-behavior.toml --lang ja examples/rtl-behavior.sv
```

| 規則 | 入力例で確認すること | 検出条件と対照例 |
|---|---|---|
| [`KL-RTL-025`](guide/KL-RTL-025.md) | `q <= d;` の後に `q <= e;` があり、最後に残るのは `e` の値 | 同じクロック処理の直列なノンブロッキング代入で同じ変数全体を再度更新する。分岐、部分代入、遅延を越えて追跡しない |
| [`KL-RTL-026`](guide/KL-RTL-026.md) | 非同期制御時に `r <= seed;` で変化し得る値を取り込む | エッジの極性が一致する単純な非同期分岐で通常時とは別の信号を同じ変数に代入する。定数リセット、同期リセット、自己保持を除く |
| [`KL-RTL-027`](guide/KL-RTL-027.md) | `always @(sel or d)` が `e` も参照しており、`e` だけの変化では起動しない | レベル感度の明示リストと、単一のブロッキング代入または同じ代入先の `if/else` を照合する。エッジ指定、`@*`、関数呼び出し、参照信号と無関係なトリガーは除く |
| [`KL-RTL-028`](guide/KL-RTL-028.md) | `flags = 8'h01` のとき、`if (~flags)` は真、`if (!flags)` は偽 | `if` の条件全体が複数ビット信号のビット反転。1 ビット、論理否定、明示比較を除く |
| [`KL-RTL-029`](guide/KL-RTL-029.md) | `if (d == 1'bx)` では `d` が X でも真にならない | `if` の条件全体が信号と X/Z を含むリテラルの `==` または `!=`。完全一致なら `===`、未知ビットの有無なら `$isunknown` を検討する |
| [`KL-RTL-030`](guide/KL-RTL-030.md) | `flags[index]` の添字が 2 ビットなので、番号 4～7 は選べない | 最小添字 0 の packed ベクタと単純な符号なし添字を照合する。定数、符号付き、計算式、十分な幅を除く。意図的な部分利用もある |

[回帰試験](../../tests/test_rtl_behavior.py)には検出例と対照例があります。言語上の根拠は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) の 4.6、10.4.2（更新順）、9.2.2.4、9.4.2（順序回路とイベント）、11.4、11.5.1、12.4（演算、ビット選択、条件分岐）です。同期化回路の背景は [Clock Domain Crossings in the FPGA World](https://research.ssl.berkeley.edu/~teq/research/Clock%20Domain%20Crossings%20in%20the%20FPGA%20World.pdf#page=6)を参照してください。

<a name="tb-options"></a>

## TB の選択式検査（21〜27）

[`--profile tb --check KL-TB-004`](guide/KL-TB-004.md) などで有効にします。静的に確認できる組み合わせを助言し、実行時の不具合の有無は判定しません。

| 項目 | ID | 適用範囲と除外 |
|---|---|---|
| 21 | [`KL-TB-004`](guide/KL-TB-004.md) | 同じ `fork` の別々の枝から引数を持つ同じモジュール内 static task を直接呼び出す。引数なし、automatic、逐次呼び出し、クラスメソッドは除外 |
| 22 | [`KL-TB-005`](guide/KL-TB-005.md) | 直接派生型から初期化した基底型の自動変数を通す非 virtual 呼び出し。隠れたメソッドと実際の解決先を示す |
| 23 | [`KL-TB-006`](guide/KL-TB-006.md) | 追加解析の `unassigned-variable` がある未初期化のローカル自動変数を通したメンバー参照。外部から代入可能なモジュール変数は除外 |
| 24 | [`KL-TB-007`](guide/KL-TB-007.md) | `==?` または `!=?` の左辺が X/Z を含むリテラルで右辺が変数等の名前。右辺のワイルドカード指定は除外 |
| 25 | [`KL-TB-008`](guide/KL-TB-008.md) | 別のファイル順で同じ遅延の実効時間単位・精度が変化。下記の比較用リストを指定 |
| 26・27 | [`KL-TB-009`](guide/KL-TB-009.md) | モジュール境界を越える単純な階層名への `force`。解決先と、先頭が所属モジュール名と一致するかを表示。ローカルの対象は除外。接頭辞の削除は提案しない |

<a name="time-order"></a>

### 時間単位の比較

例えば、先頭の 2 ファイルがそれぞれ異なる `timescale` 指令を持ち、最後のモジュールに `#1` があるとします。

```sh
printf '%s\n' b.sv a.sv test.sv > alternate.f
build/kirima-lint --profile tb --single-unit a.sv b.sv test.sv --time-order alternate.f --format json
```

`--time-order` で `KL-TB-008` が有効になります。比較リストには元と同じファイルを別順で指定します。パスはリストの場所を基準にし、コンパイルオプションは元の構成を共有します。両方を解析し、同じ位置・階層の単位なし数値リテラルによる遅延を照合します。ゼロ、単位付き、式、対応先が曖昧な遅延は比較しません。`timingComparison` に母数と照合数、取得できれば関連位置にモジュール直前の指令を記録します。比較先の失敗でも解析未完了となります。比較先だけに出る無関係な警告は集計しません。

<a name="uvm"></a>

## UVM の戻り値（選択式）

`--profile tb --check KL-UVM-001 --check KL-UVM-002` で有効にします。呼び出し先を解決して所属パッケージ、クラス、メソッド、引数、1 ビットの戻り値を確認します。呼び出し文の `unused-result` は元の警告を記録した 1 件にまとめ、明示的な `void'` では助言に留めます。分岐、代入、別の関数に渡した結果は対象外です。

- **[KL-UVM-001](guide/KL-UVM-001.md)**　`uvm_pkg::uvm_config_db#(T)::get` の成否を破棄した場合、必須設定か、取得できない場合の既定値を設けたかを確認します。
- **[KL-UVM-002](guide/KL-UVM-002.md)**　`uvm_pkg::uvm_object::compare` の成否を破棄した場合、独自の報告処理を含め、不一致をテストの合否へ反映しているかを確認します。実行時に比較した回数や不一致を見逃した事実は判定しません。

[模擬宣言でのテスト](../../tests/test_uvm.py)のほか、Accellera UVM 2020.3.2 の実際の宣言で両方の未使用、明示破棄、分岐による確認を試しました。[固定版の 2 案件](../EVALUATION.ja.md)ではプロジェクト側の追加指摘は 0 件、外部ライブラリの `uvm_sequencer_base.svh` で明示破棄の助言が各 1 件です。必須設定の取得漏れとは断定できません。

<a name="sva"></a>

## SVA のサンプリング（選択式）

`--profile tb --check KL-SVA-001 --check KL-SVA-002` で有効にします。明示した単一の立ち上がり・立ち下がりイベントを持つ `assert property` に限定します。暗黙のクロック、イベントの `iff`、`disable iff`（`default disable iff` を含む）、複雑なシーケンス、手続き内の分岐に置いたアサーションは未判定です。

- **[KL-SVA-001](guide/KL-SVA-001.md)**　単純な比較のオペランドに直接 `$past(signal)` または `$past(signal, N)` があるとき、クロック、信号、履歴の深さを示します。最初の N サンプルで利用できる履歴と初期値を確認してください。含意、ゲート付きの参照、別のクロックを指定した参照は除外します。
- **[KL-SVA-002](guide/KL-SVA-002.md)**　`|->`、`|=>` の単純な前件が既知の定数の真なら、各イベントで後件を要求する意図かを確認します。マッチしない定数の偽は既存の `seq-no-match` を使用します。実際の評価回数や空虚な成功の有無は判定しません。

[境界例](../../tests/test_sva.py)で検出と除外を確認しました。[固定版の 2 案件](../EVALUATION.ja.md)で追加指摘は 0 件です。対象外の構文の安全性は保証しません。

<a name="coverage"></a>

## カバレッジのシード依存（選択式）

[`--profile tb --check KL-COV-001`](guide/KL-COV-001.md) で[項目 28](../PITFALLS.ja.md) の一部を検査します。モジュールに宣言したイベント・引数なしの covergroup で、cross の全軸を異なる変数の明示的な coverpoint に解決し、各変数に次の条件を確認できたときだけ助言を出します。

- モジュールの単純なビットベクタで、宣言時の初期値がない。
- 駆動元は `initial` 内の一つのブロッキング代入で、変数全体に引数なしの `$urandom` または異なる上下限の `$urandom_range` を直接代入する。範囲指定は整数リテラルに限定する。
- coverpoint 以外に別の参照を見つけた場合は、読取り専用でも見送る。階層参照、明示 bin、`iff`、関数を介した代入にも助言を出さない。

[検出例](../../tests/cases/cross.sv)の片方を `y = 0;` にすると対象外です。[対照試験](../../tests/test_coverage.py)には別プロセスの force と同一プロセスの追加代入も含めました。重要な組み合わせを指定して試験する場合、乱数列や分布への影響を確認してください。サンプル回数、実際の未達、到達不能は判定しません。[固定版の 2 案件](../EVALUATION.ja.md)にこの規則を追加した場合の追加指摘は 0 件でした。実行環境に依存する項目 29 は保留しています。

<a name="suite-pitfalls"></a>

## kirimasim-tests から得た検査（選択式）

[kirimasim-tests](https://github.com/kurochan001/kirimasim-tests/tree/05445883cd0c6ef02ee66180a11a4d256b7835b1/tests) の言語仕様テストや[過去に修正された事例](../EVALUATION.ja.md#suite-pitfalls)から、コードを読む段階で確認できる条件を選びました。仕様確認のために意図して使う記述もあります。指摘だけで設計の誤りや実行時の入力値は確定できません。

個別に使うときは `--profile rtl --check KL-RTL-031` や `--profile tb --check KL-SVA-003` のように指定します。まとめて試す場合は [RTL 用](../../examples/rtl-pitfalls.toml)または [TB 用](../../examples/tb-pitfalls.toml)の設定を `--config` に渡します。各 ID から図と実行例を開けます。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) に対応します。

### RTL の代入

| ID と重大度 | 検出する内容 | 主な条件と対象外の例 |
|---|---|---|
| [`KL-RTL-031`](guide/KL-RTL-031.md) · 助言 | 同じ要素数の固定長 unpacked 配列を名前どうしで一括代入すると、最外次元の宣言が逆向きでも左から順に値が移ります。たとえば `src[0:3]` から `dst[3:0]` への代入では `src[0]` が `dst[3]` に入ります。（§7.6） | 向きが同じ配列、スライス、要素ごとの代入は除きます。packed ベクタは KL-RTL-008 で調べます。 |
| [`KL-RTL-032`](guide/KL-RTL-032.md) · 助言または統合した警告 | `{a + b}` では加算の幅が連結の内側で決まります。8 ビットの 255 と 1 を足すと、9 ビットへ拡張する前に 0 になります。（§11.6.1） | 符号なしの単純な 2 項を足し、単一要素の連結でより広い値に代入する形に限ります。明示キャスト、複数要素、符号付き演算は除きます。 |

### テストベンチのデータと制約

| ID と重大度 | 検出する内容 | 主な条件と対象外の例 |
|---|---|---|
| [`KL-TB-010`](guide/KL-TB-010.md) · 警告 | `initial` 内の宣言でも、静的変数の初期化はプロセスの開始に先行します。対象の実行中に自分のハンドルを取得するには、宣言と代入を分けます。（§6.8、6.21、9.7） | 組み込みの `std::process::self()` を静的初期値として直接呼ぶ場合が対象です。automatic 局所変数、同名のユーザー定義メソッド、実行文での代入は除きます。 |
| [`KL-TB-011`](guide/KL-TB-011.md) · 助言 | `first`、`last`、`next`、`prev` にキー型より狭い整数を渡すと、切り詰めを示す −1 も真になります。1000 の下位 8 ビットは 232 です。（§7.9.8） | if・while・do while・for の条件全体が直接の呼び出し、またはその論理否定の場合に限ります。戻り値を保存する形、明示比較、幅が十分な変数は除きます。 |
| [`KL-TB-012`](guide/KL-TB-012.md) · 助言または統合した警告 | `sum()` の集約幅は、要素または `with` 内の式の型で決まります。8 ビットの 200 と 100 を足すと 44 になり、32 ビットの変数へ代入しても 300 には戻りません。（§7.12.3、18.5.7.2） | 符号なし整数の固定長配列で、より広い変数への代入・初期化または制約の比較を調べます。1 要素、動的配列、十分な拡幅は除きます。必要幅は要素数と型の範囲から求めます。 |
| [`KL-RAND-003`](guide/KL-RAND-003.md) · 助言 | `dist` は重みを符号なしで解釈します。32 ビットの −1 は 4,294,967,295 となり、他の項との相対的な重みが大きく変わります。（§18.5.3） | 制約の `:=` または `:/` で負と確定する符号付き定数が対象です。非定数、符号なしの式、0、正数、未知値は除きます。 |
| [`KL-RAND-004`](guide/KL-RAND-004.md) · 助言 | 4 ビット同士の `a + b == 4'd2` は a と b がともに 9 でも成立します。比較する値を 5 ビットにすると、加算結果 18 と 2 が区別されます。（§11.6、18.3） | クラス制約やインライン制約の等価・不等価・大小比較で、片側に符号なしの単純な加算がある場合を調べます。明示的な剰余、キャスト、幅の足りる式は除きます。 |

`KL-RTL-032` と `KL-TB-012` は、同じインスタンス本体、位置、変換前後の幅に対応する `slang/width-expand` を統合します。元の警告の重大度を保ち、JSON の `originalDiagnostics` に元の診断を残します。`sign-conversion` などの独立した警告は別に表示します。

### アサーションとカバレッジ

| ID と重大度 | 検出する内容 | 主な条件と対象外の例 |
|---|---|---|
| [`KL-SVA-003`](guide/KL-SVA-003.md) · 助言 | `$onehot` は 1 がちょうど一つ、`$onehot0` は一つ以下なら真です。X/Z は 1 の個数に含まれません。（§20.9） | 即時 assert または明示クロックの単純な assert property で 4 値の信号名を検査します。2 値、表示、含意、1 ビットの `$onehot` を除きます。別信号や一部分だけのガードは全体を保護しません。 |
| [`KL-SVA-004`](guide/KL-SVA-004.md) · 警告 | `assert final` の成功時と失敗時の処理は Postponed 領域で動きます。呼び出した関数がモジュール変数に書き込む場合も、その時刻の値を変更してしまいます。（§16.4、4.4.2.9） | 直接呼ぶ関数やタスクの先頭から、分岐や遅延などに至るまでの代入・増減を追います。表示だけの処理、局所変数だけの更新、`assert #0`、多段呼び出しは対象外です。 |
| [`KL-COV-002`](guide/KL-COV-002.md) · 助言 | `(1 => 2, 3 => 4)` は中間値が 2 または 3 になる 3 サンプルの遷移です。独立した 2 本の遷移はそれぞれ括弧で囲みます。（§19.5.2） | 通常の遷移ビンで 2 個の矢印に挟まれた値のリストを調べます。整数リテラルと名前を扱い、端のリストだけ、反復、範囲、ワイルドカードは除きます。 |
| [`KL-COV-003`](guide/KL-COV-003.md) · 助言 | 保存前後のトグル数を比べるとき、最初の照会結果や保存ステータスの変化が測定対象に含まれることがあります。（§40.3.2.3、40.3.2.5） | モジュールの initial で照会、保存、再照会を連続して別々のモジュール変数へ代入し、後で直接比較する形を扱います。同じ自階層または祖先を対象とする場合に限り、子だけの測定、未解決の名前、最大値の照会は除きます。 |

回帰テストには[式と制約](../../tests/test_expression_pitfalls.py)、[配列](../../tests/test_array_pitfalls.py)、[プロセスとアサーション](../../tests/test_assertion_pitfalls.py)、[カバレッジ](../../tests/test_cov_pitfalls.py)、[図解の実行例](../../tests/test_pitfall_guides.py)があります。

<a name="uvm-contracts"></a>

## UVM の呼び出しと条件式（選択式）

[kirimasim-uvm-tests の 2 種類の UVM による検証](../EVALUATION.ja.md#uvm-contracts)で確認した事例です。すべて既定で無効です。例として `--profile tb --check KL-UVM-005` を指定するか、[設定例](../../examples/uvm-contracts.toml)を使います。混在構成では TB と分類した箇所だけを検査します。

UVM の 6 規則は `uvm_pkg` の宣言元と型を解決し、助言を出します。たとえばパッカーのマクロが `$bits` で転送幅を切り替える場合、定数条件で選ばれない if の分岐は検査から外します。下表の UVM の節番号は IEEE 1800.2-2020 に対応します。

| ID | 検出する内容 | 判定の範囲と注意点 |
|---|---|---|
| [`KL-UVM-004`](guide/KL-UVM-004.md) | `uvm_field_op::set` で `UVM_PACK` と `UVM_UNPACK` を同時に指定すると、パックとアンパックのどちらを実行するのか決まりません。ライブラリがエラーを出さない場合もあります。（§5.7.2.2） | 第 1 引数の定数値を、読み込んだ `uvm_pkg` の COPY、COMPARE、PRINT、RECORD、PACK、UNPACK、SET の各操作ビットと照合します。同じビットの別名、ユーザー定義のビット、実行時にしか分からない値は数に加えません。 |
| [`KL-UVM-005`](guide/KL-UVM-005.md) | `pack_field_int` の入力が 64 ビットなら、サイズに 65 を渡しても 65 ビット目は渡せません。アンパック時はメソッドの戻り値の型が上限です。（§16.5.4.8–9、16.5.4.16–17） | 対象は `pack_field_int`、`pack_field`、`unpack_field_int`、`unpack_field` です。サイズが正の定数で宣言幅を超えるときに報告します。動的な幅や定数条件で選ばれない経路は除きます。パッカー全体の残容量は調べません。 |
| [`KL-UVM-006`](guide/KL-UVM-006.md) | `start_item` と `finish_item` はシーケンスアイテムを受け取ります。シーケンス自身も型の上ではアイテムを継承しているため、誤った引数がコンパイルを通ることがあります。（§14.2.6.2–3） | 第 1 引数の `null` リテラルと、暗黙変換前の型が `uvm_sequence_base` またはその派生型の値を調べます。通常のアイテムハンドルの実行時の中身や `start(null)` は対象外です。`is_item()` か `uvm_sequence_base` への `$cast` でアイテムと確かめた分岐も除くため、`` `uvm_do(子シーケンス) `` は指摘しません。 |
| [`KL-UVM-007`](guide/KL-UVM-007.md) | `default_sequence` に要求データの型を渡すと、シーケンスを起動できない場合があります。ラッパーの型が合っていても、登録先のクラスがシーケンスかどうかを確認します。（§15.3.5） | `uvm_config_db#(uvm_object_wrapper)::set` でキーが文字列リテラル `"default_sequence"`、値が標準のオブジェクト登録型を返す直接の `get_type()` の場合を調べます。動的なキー、変数経由のラッパー、実行時のファクトリ置換は判定しません。 |
| [`KL-UVM-008`](guide/KL-UVM-008.md) | TLM-2 の終端ターゲットソケットは接続先です。`target.connect(initiator)` のように終端側を呼び出し元にすると、メソッドが存在しても接続方向が不正です。（§12.3.5.1.4、12.3.5.3.4） | `uvm_tlm_b_target_socket` と `uvm_tlm_nb_target_socket` が宣言した `connect` を調べます。引数として渡すターゲット、パススルー型、利用者が別に定義したメソッドは除きます。 |
| [`KL-UVM-009`](guide/KL-UVM-009.md) | IEEE 1800.2 では `uvm_reg_mem_built_in_seq` は仮想クラスです。具象クラスとして宣言したライブラリで直接生成できても、別の実装ではコンパイルが止まることがあります。（§E.8.1） | `uvm_pkg` の対象クラスを直接生成する式を調べます。具象派生クラス、`super.new`、マクロ展開やライブラリ内の生成は対象外です。仮想宣言に対するコンパイラエラーがある場合はそれを優先します。 |
| [`KL-TB-013`](guide/KL-TB-013.md) | `flags` が `4'b0110` のとき、`!$onehot(flags)` は真です。それでも `flags & !$onehot(flags)` は 0 です。右辺の 1 ビットがゼロ拡張され、左辺の最下位しか判定に効きません。（IEEE 1800-2023 §11.4.7、11.4.8、11.6.1） | if、while、do while、for の条件全体が、符号なしの多ビット信号名と 1 ビットの否定・比較・対象のシステム関数とのビット AND のときに検出します。左右の順は問いません。数値マスク、ビット選択、符号付きベクタ、明示キャストは除きます。 |

`KL-TB-013` は UVM を使わないコードにも適用できます。対象のシステム関数は `$onehot`、`$onehot0`、`$isunknown` です。原則は助言で、同じインスタンス本体・演算子の `slang/bitwise-op-mismatch` があるときは元の警告を統合し、重大度と `originalDiagnostics` を保持します。

[フラグと幅](../../tests/test_uvm_values.py) · [シーケンス](../../tests/test_uvm_sequences.py) · [TLM-2 と生成](../../tests/test_uvm_contracts.py) · [条件式](../../tests/test_boolean_guard.py) · [図解の実行例](../../tests/test_uvm_guides.py)

<a name="sva-formal"></a>

## SVA の前提と判定時点

[評価結果と再現手順](../EVALUATION.ja.md#sva-formal) · [設定例](../../examples/sva-formal.toml) · [図解と実行例](guide/README.md#sva)

8 規則とも `tb` 用の助言です。1 件だけ調べる場合は `--profile tb --check KL-SVA-005`、一般向け 7 規則なら `--config examples/sva-formal.toml` を使います。明示した単一の 1 ビット信号の立ち上がりまたは立ち下がりを対象とします。意図的な記述もあるため、自動修正は行いません。

| ID | 検出条件と確認点 |
|---|---|
| [`KL-SVA-005`](guide/KL-SVA-005.md) | `assume property` が含意の前件の必須条件を禁止します。前件が一度も成立せず成功する場合があるので、前件そのものをカバーします。 |
| [`KL-SVA-006`](guide/KL-SVA-006.md) | 前提が `cover property` に必要な値や組み合わせを禁止します。禁止した論理積の全項が必要な場合も検出します。 |
| [`KL-SVA-007`](guide/KL-SVA-007.md) | 前提同士が矛盾します。宣言時に 1 に初期化した変数を使う `!at_start \|\| !rst_n` と `rst_n` は、初回まで 1 を保った場合の矛盾として `initialOnly` を付けます。 |
| [`KL-SVA-008`](guide/KL-SVA-008.md) | `\|=>` に直接続く `##` の遅延に 1 拍を足し、前件終端からの位置を示します。上限なしのとき `offsetMax` は `null` です。 |
| [`KL-SVA-009`](guide/KL-SVA-009.md) | 前件が範囲遅延で結ぶ 2 項、または非空の連続反復で、複数の終端を取り得ます。`##[+]`、`##[*]`、`a[+]` も含みます。`first_match` を付けると意味が変わります。 |
| [`KL-SVA-010`](guide/KL-SVA-010.md) | 固定長の前件に `\|=> $past(b)` または `\|=> $past(b,1)` が続くと、判定は次のサンプルでも参照するのは前件終端の値です。比較式内の参照は除きます。 |
| [`KL-SVA-011`](guide/KL-SVA-011.md) | 前件の `and` が固定長で終端の異なる 2 列を結びます。共通の開始点から両方の終端と後件の開始位置を示します。`intersect` は終端の一致も要求します。 |
| [`KL-SVA-012`](guide/KL-SVA-012.md) | 対象フォークで後からの `disable iff` が、早い段階の違反やカバー成立を見えなくする可能性を示します。`earlyOffset` と `lastOffset` を手掛かりに波形と照合します。 |

`005`〜`007` は、同じモジュール直下で同一の信号とエッジを使うプロパティを 2 件ずつ比較します。1 ビット信号とその否定を論理積から取り出します。通常の論理和、手続き内の検査、無効化条件や既定の無効化がある場合、状態遷移の推論は対象外です。`007` で無条件の矛盾を報告したエッジでは、連鎖する `005` と `006` を抑えます。

`008`〜`011` は `assert property` に直接書いた含意を対象とします。独立した注意点があれば複数の ID を報告します。`012` は `kirimasim-formal` フォーク `38d1670`（`svlang 6c25f24`）用に `--check KL-SVA-012` で追加します。明示した単一信号またはその否定による無効化と、途中で違反が決まり得る固定長の列、有限の範囲遅延、`first_match`、`if … else nexttime` の一部を扱います。カバーは有限の範囲で早く成立し得る形に限ります。ツールの版や波形は自動判定しません。

<a name="unr-coverage"></a>

## UNR とカバレッジ

[実測と再現手順](../EVALUATION.ja.md#unr-coverage) · [コードカバレッジの図解](guide/README.md#unr) · [測定条件の図解](guide/README.md#cov)

9 規則とも既定では無効です。個別に選ぶには `--profile rtl --check KL-RTL-033` や `--profile tb --check KL-COV-004` を使います。`mixed` では指定した役割のファイルだけを調べます。RTL 内の cover を含めて両方調べるには、同じ入力に `--config examples/rtl-unr.toml` と `--config examples/tb-unr.toml` を別々に適用します。

| ID | 検出条件と確認点 |
|---|---|
| [`KL-RTL-033`](guide/KL-RTL-033.md) | 4 値の通常の `case` が 2 値の全符号を列挙し、空でない `default` を持ちます。X/Z が生じる条件と復帰仕様を確認します。 |
| [`KL-RTL-034`](guide/KL-RTL-034.md) | 単一の定数項目の直下で選択値自身のビットを `if` で調べています。その項目で通らない側と宣言上のビット番号を示します。 |
| [`KL-RTL-035`](guide/KL-RTL-035.md) | 初期化した内部 1 ビット変数に、立ち上がりの `always_ff` で逆の定数だけを条件付きで書きます。初期値へ戻る方向のトグルを確認します。 |
| [`KL-RTL-036`](guide/KL-RTL-036.md) | 同一のクロック手続きで 1 ビットの内部変数に逆の定数を続けてブロッキング代入します。時刻ごとの確定値では途中の変化を見落とし得ます。 |
| [`KL-RTL-037`](guide/KL-RTL-037.md) | `case` の選択変数の初期値とすべての定数代入にない値を、単独の項目か同一手続き内の直接の等値条件で調べます。異常復帰用の状態か確認します。 |
| [`KL-RTL-038`](guide/KL-RTL-038.md) | `if (c == K) … else if (c > K) … else c <= c + 1` の単位加算で、初期値と他の定数代入はすべて K 以下です。上限超過時の検査方法を確認します。 |
| [`KL-COV-004`](guide/KL-COV-004.md) | 同一サンプルの必須条件で、ベクトル全体の等値比較とその 1 ビットの条件が矛盾します。`index` は宣言上の添字、`lsbOffset` は最下位からの距離です。 |
| [`KL-COV-005`](guide/KL-COV-005.md) | 論理比較がすべての 2 値符号を除外します。X/Z を含むと論理不等式の一部が未知になるため、通常の `case` の `default` と同じ測定にならない場合があります。 |
| [`KL-COV-006`](guide/KL-COV-006.md) | 同じモジュール直下でラベルが異なり、同一クロック・エッジで束縛済みの式が同じです。最初のラベルと対にして、対応させる測定点を確認します。 |

`033` と `034` は通常の `case` に限り、動的な項目、X/Z のある項目、ワイルドカードは除きます。`035`〜`038` は書き込み元を一つの手続きに絞れる内部変数を扱います。`037` と `038` は宣言時に初期化した符号なしの 2〜64 ビット変数、単一の立ち上がりの `always_ff` と全体へのノンブロッキング代入が対象です。部分書き込み、複数の駆動元、参照ポート経由の更新が疑われる場合は見送ります。

`004`〜`006` は明示クロックの `cover property` の単一サンプルを扱います。`004` は 64 ビット以下、`005` は 12 ビット以下の符号なしの値に限ります。`006` は無効化条件、関数呼び出し、別階層のラベルを除き、代数的に同値な別の式まで探しません。意図的な重複もあるため、ラベルを自動で統合しません。

助言は静的な確認点です。証明、測定回数の置き換え、カバレッジの自動除外は行いません。

<a name="ddr"></a>

## DDR の変異試験

[実測と再現手順](../EVALUATION.ja.md#ddr) · [RTL の図解](guide/README.md#ddr-rtl) · [TB の図解](guide/README.md#ddr-tb)

すべて選択式の助言です。個別には `--profile rtl --check KL-RTL-039` や `--profile tb --check KL-TB-014` で指定します。`mixed` では該当する役割のファイルだけを検査します。

| ID | 検出条件と確認事項 |
|---|---|
| [`KL-RTL-039`](guide/KL-RTL-039.md) | 両辺の `+:` 選択幅が要素間隔より 1 ビット短い等値・不等値比較。捨てた最上位が管理ビットか、行番号の一部かを確認します。 |
| [`KL-RTL-040`](guide/KL-RTL-040.md) | 同一バスの上下の範囲に挟まれた隣接 2 ビットだけが逆順の連結。アドレス変換表と照合します。 |
| [`KL-RTL-041`](guide/KL-RTL-041.md) | `always_ff` で、許可信号とデータビットによるクリアが同一フラグのセットより優先。新しいイベントと W1C が重なる場合の仕様を確認します。 |
| [`KL-RTL-042`](guide/KL-RTL-042.md) | 2 信号の論理和で一括クリアする同幅の自己加算カウンタ群のうち 1 個だけ信号を読む代入。リセットとクリアを別々に試します。 |
| [`KL-RTL-043`](guide/KL-RTL-043.md) | 同じチャネルの VALID の否定を READY に直接、または論理和の項として連続代入。待機中のアドレスや空きの条件を確認します。 |
| [`KL-RTL-044`](guide/KL-RTL-044.md) | 入力 WSTRB と、全幅に複製した WLAST のビット OR。最終ビートで一部または全バイトが無効な場合を試します。 |
| [`KL-TB-014`](guide/KL-TB-014.md) | `$realtime` を同じ実数定数で割って掛け、明示的に整数化。時間単位と精度、丸める箇所を確認します。 |
| [`KL-TB-015`](guide/KL-TB-015.md) | 換算した `$realtime` と変数を含む値を実数で `==`、`!=` 比較。隣り合う時刻を区別できるか確認します。 |
| [`KL-TB-016`](guide/KL-TB-016.md) | 実数の目標値から現在時刻を引く遅延制御。長時間経過後にも意図した刻みに丸められるか調べます。 |
| [`KL-TB-017`](guide/KL-TB-017.md) | 偽のリテラルだけの `if`、または論理積・論理和全体がリテラルで決まる `if` や `return`。負例で検査が機能するか確認します。 |

バス規則では大文字小文字を区別せず、`s_axi_awvalid` と `s_axi_aw_ready` のように接頭辞とチャネルを合わせます。043 は AW、W、B、AR、R の 1 ビット入出力が対象です。044 は W のみで、WLAST は内部信号でも構いません。これらはドライバや式の検査です。AXI 違反やデータ破損の有無は設計仕様と接続先に照らして確認してください。

時刻換算の倍率は正の実数リテラルまたは実数パラメータが対象です。014 と 015 は倍率 1 を除きます。017 は機能選択用パラメータ、X/Z を含むリテラル、単独の定数を返す処理を除きます。

<a name="template"></a>

## UVM テンプレートの変異試験と集計

[評価と再現手順](../EVALUATION.ja.md#template) · [DMA とレジスタの図解](guide/README.md#template-rtl) · [カバレッジの図解](guide/README.md#cov)

すべて選択式の助言です。個別には `--profile rtl --check KL-RTL-046` や `--profile tb --check KL-COV-007` で指定します。`mixed` では各ファイルの役割に従います。

| ID | 検出条件と確認事項 |
|---|---|
| [`KL-RTL-045`](guide/KL-RTL-045.md) | 余りからレーンマスクを作る `case` で、下位から指定数だけ 1 にする規則に 1 項目だけ不一致。余り 0 は全ビット 1 の `default` で扱う表が対象です。 |
| [`KL-RTL-046`](guide/KL-RTL-046.md) | 下位のゼロ埋めが同じベースとオフセットのビット OR。両方の同じビットが 1 になる入力で、加算と結果を比べます。 |
| [`KL-RTL-047`](guide/KL-RTL-047.md) | 桁上がりを含む和をアドレス空間の大きさと `>=` で比較。長さがバイト数なら等号のとき最終バイトまで収まります。 |
| [`KL-RTL-048`](guide/KL-RTL-048.md) | ゼロを既定値とする `always_comb` の読み出しで、全幅の入力を 2 個以上そのまま通し、1 個だけ上位を定数マスクで落とします。 |
| [`KL-RTL-049`](guide/KL-RTL-049.md) | 入力ポートと同じ幅の信号を下位だけ取り出し、上位をゼロにして接続。上位ビットを 1 にした読み出しを試します。 |
| [`KL-RTL-050`](guide/KL-RTL-050.md) | セット優先のフラグ群で、個別にクリアする別の 2 フラグ以上にまたがるリダクション OR を検出。書き込みデータのビットを照合します。 |
| [`KL-COV-007`](guide/KL-COV-007.md) | カバーポイントの通常の `bins ... = default` を示します。観測用のビンを達成率や未達目標に含めていないか集計側を確認します。 |
| [`KL-COV-008`](guide/KL-COV-008.md) | カバーポイントまたはクロスの `option.weight` に定数 0 を設定。測定は続いてもインスタンスの達成率に寄与しません。 |
| [`KL-TB-018`](guide/KL-TB-018.md) | kirimasim 0.7.4 専用。固定長の非パック配列の範囲を DPI-C の入力オープン配列に直接渡す形。動的配列やキュー全体は除きます。 |

既存の [KL-RTL-041](guide/KL-RTL-041.md) はクリアとセットの優先順位を確認します。[KL-RTL-042](guide/KL-RTL-042.md) は通常時の自己加算を `else` のない `if` で許可するカウンタにも対応しました。2 規則は従来どおり個別に有効化できます。

集計用の検査は宣言を示すもので、実行時のビン数やスクリプトの正しさは判定しません。DPI-C の助言は `--profile tb --check KL-TB-018` で明示的に選びます。ツールのバージョンを自動検出する機能はありません。

<a name="kirima-uvm"></a>

## Kirima UVM の検証例から得た移植時の注意点

[2 版での評価と再現手順](../EVALUATION.ja.md#kirima-uvm) · [設定ファイル](../../examples/tb-kirima-uvm.toml)

すべて `tb` 用の選択式の助言です。`uvm_pkg` の宣言に解決できた呼び出しや型を調べます。ライブラリの版や実行時の状態を自動判定する機能はありません。意図的に境界条件を試すテストでも指摘します。

| 図解と例 | 検出内容 | 検証記録 |
|---|---|---|
| [`KL-UVM-010`](guide/KL-UVM-010.md) | `uvm_config_db::set` の `field_name` にワイルドカードか正規表現を指定。Accellera 2020.3.2 では名前の完全一致が必要です。 | [config-field](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/config-field.ja.md) |
| [`KL-UVM-011`](guide/KL-UVM-011.md) | 簡易パターン内の `^`、`$`、縦線、波括弧、バックスラッシュ。DPI の有無や実装で解釈が変わります。 | [glob-literal](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-literal.ja.md) |
| [`KL-UVM-012`](guide/KL-UVM-012.md) | 簡易パターンの `+`。正規表現の DPI を使わない Accellera 版でも 1 文字以上に一致させるには `?*` を検討します。 | [glob-plus](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/glob-plus.ja.md) |
| [`KL-UVM-013`](guide/KL-UVM-013.md) | `uvm_comparer.set_show_max(0)`。フィールド不一致の表示が無制限になる版と抑止される版があります。 | [show-max](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/show-max.ja.md) |
| [`KL-UVM-014`](guide/KL-UVM-014.md) | `set_response_queue_error_report_enabled(0)`。満杯時に応答を破棄してもエラーが出ません。 | [response-report-default](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response-report-default.ja.md) |
| [`KL-UVM-015`](guide/KL-UVM-015.md) | `set_response_queue_depth(0)`。新しい応答を格納できません。無制限は `-1` です。 | [response-depth-check](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/response-depth-check.ja.md) |
| [`KL-UVM-016`](guide/KL-UVM-016.md) | `uvm_reg.set_frontdoor(null)` の直接指定。Accellera 版では null を参照します。`uvm_mem` は対象外です。 | [frontdoor-clear](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/frontdoor-clear.ja.md) |
| [`KL-UVM-017`](guide/KL-UVM-017.md) | `uvm_reg_bus_op.n_bits` の `/ 8`、`>> 3`、`>>> 3` で最終バイトの端数が落ちます。 | [bus-partial-bits](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/bus-partial-bits.ja.md) |
| [`KL-UVM-018`](guide/KL-UVM-018.md) | `uvm_reg_bus_op.kind` とバースト種別の比較や通常の `case`。各ビートの通常種別を同じ分岐に併記した `case` と、同じ `||` または `&&` の条件で通常種別も比べる式は除きます。 | [mem-bus-kind](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/mem-bus-kind.ja.md) |
| [`KL-UVM-019`](guide/KL-UVM-019.md) | `uvm_reg_item.set_value_size` の直後の `get_value`、`set_value` で添字が要素数以上です。 | [reg-item-index](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/reg-item-index.ja.md) |
| [`KL-UVM-020`](guide/KL-UVM-020.md) | 宣言で生成した自動変数の `uvm_queue` が空のまま `pop_front` または `pop_back` を呼んでいます。 | [queue-empty](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/queue-empty.ja.md) |
| [`KL-UVM-021`](guide/KL-UVM-021.md) | 同じトランザクションの `accept_tr` または `begin_tr` の直後に記録を有効化・無効化しています。 | [tr-state](https://github.com/kurochan001/kirima-uvm/blob/9c4ed797e6c548fa7c8fb445095e44477062c0c8/checks/tr-state.ja.md) |

`011` と `012` は `uvm_is_match` のパターンと `uvm_config_db::set` の `inst_name` を調べ、`/.../` は除外します。`010`〜`015` は定数だけを対象にします。`019` と `021` は同じ変数に対する連続した操作に限定します。`020` は他の用途で参照された時点や制御の分岐で空の追跡を打ち切ります。

<a name="series-verification"></a>

## kirimasim シリーズ 6 リポジトリの検証例

[評価と再現手順](../EVALUATION.ja.md#series-verification) · [RTL 2 規則](../../examples/rtl-series.toml) · [TB 8 規則](../../examples/tb-series.toml) · [AMS 1 規則](../../examples/tb-ams.toml)

すべて選択式の助言です。例として、ベクトルの変化だけを調べるには `--profile tb --check KL-SVA-014` を指定します。表の検証例は規則の着想元です。意図的な試験や、既に対策を含むコードもあります。

| 図解 | 確認する記述 | 検証例 |
|---|---|---|
| [`KL-RTL-051`](guide/KL-RTL-051.md) | 遅延のない連続代入をたどると、書き込むビット自身に戻ります。固定範囲や連結をビットごとに区別します。 | [bit_cycles.py](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/tests/bit_cycles.py#L520-L580) |
| [`KL-RTL-052`](guide/KL-RTL-052.md) | 常時許可または要求直結の許可信号に対し、処理中の分岐がフラグと応答を下げるだけです。連続受理時に応答が抜けないか確認します。 | [W2](https://github.com/kurochan001/kirimasim-bench/commit/048abfd43ec572791c135497813d77bb7af35802) |
| [`KL-COV-009`](guide/KL-COV-009.md) | クラスの浅いコピー直後、コピー先の埋め込み covergroup に対してガードなしで `sample()` などを呼びます。 | [#432](https://github.com/kurochan001/kirimasim/issues/432) |
| [`KL-COV-010`](guide/KL-COV-010.md) | ビンの定義に使うインスタンス定数の代入が、コンストラクタ内で covergroup 生成より後です。`iff` やサンプル時だけの参照を除きます。 | [#467](https://github.com/kurochan001/kirimasim/issues/467) |
| [`KL-SVA-013`](guide/KL-SVA-013.md) | クロック付き並行プロパティで `const'` の現在値とサンプル値を比較するか、`$sampled` または `$past` の第 1 引数にこのキャストを使います。 | [#435](https://github.com/kurochan001/kirimasim/issues/435) |
| [`KL-SVA-014`](guide/KL-SVA-014.md) | `$rose` または `$fell` に複数ビットの非定数整数式を渡します。見るのは最下位ビットで、`[0:3]` では添字 3 です。 | [sampled.py](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/tests/sampled.py#L103-L113) |
| [`KL-SVA-015`](guide/KL-SVA-015.md) | 子の同一サンプルの含意で前件となる入力を、親入力から直接または 1 本の配線経由で渡しています。前提を誰が保証するか確認します。 | [contracts.sv](https://github.com/kurochan001/kirimasim-formal-native/blob/179ed5d0b443d22682fdeb1bf351408bf21f216a/examples/contracts.sv#L3-L17) |
| [`KL-SVA-016`](guide/KL-SVA-016.md) | 同一モジュールの `assume` と `assert` で、クロック、エッジ、単純な無効化条件、時間演算子を含む式が一致します。 | [boundaries.py](https://github.com/kurochan001/kirimasim-formal/blob/5869a35d344e6f073806e178faa0c42323472db1/kirima/boundaries.py#L57-L73) |
| [`KL-TB-019`](guide/KL-TB-019.md) | `$value$plusargs` の成否を捨て、初期値や先行参照のないファイル名を同じ直列ブロックで `$readmemh`、`$readmemb`、`$fopen` のいずれかに渡します。 | [REGFILE](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/PLAN.ja.md#L235-L246) |
| [`KL-TB-020`](guide/KL-TB-020.md) | `$error` の直後に `$finish` があります。終了値だけで判定する環境ではエラーが合格扱いになり得ます。 | [m1c](https://github.com/kurochan001/kirimasim-regress/blob/837de5d7484428d59c7f60409ca7bbbbd56b0d8c/docs/notes/m1c-proposal.ja.md#L31-L44) |
| [`KL-AMS-001`](guide/KL-AMS-001.md) | 同一モジュール内の 1 ビットのネットや変数が、ASCII の大文字と小文字を区別しないブリッジで同じ名前になります。 | [ambiguous.sv](https://github.com/kurochan001/kirimasim-ams/blob/21c351a15f5821734bab2e35362e0c6b9c181777/tests/ambiguous.sv#L3-L7) |

`KL-RTL-051` はモジュール直下でビット展開量を制限し、動的な添字や階層をまたぐ経路は追いません。`052` は W2 と同じ要求・許可・応答有効の命名と分岐を想定します。連続受理が可能で、受理ごとに応答が必要な場合に使います。

`KL-SVA-015` は上位環境の制約を証明しません。`016` は構文木と参照先を比べます。論理的に等価な式を網羅しません。`KL-TB-019` は別プロセスやタスクを通じた初期化を、`KL-AMS-001` はネットリストや `+ams_scope` を調べません。

<a name="verification"></a>

## RTL の値、テストベンチの刺激、UVM の照合と仲裁

[実例と再現手順](../EVALUATION.ja.md#verification) · [RTL 2 規則](../../examples/rtl-verification.toml) · [TB・UVM 8 規則](../../examples/tb-verification.toml)

いずれも選択式の助言です。`KL-RTL-053` を既存の幅拡張警告と統合する場合は警告の重大度を維持します。表のリンクには正常例や計画も含みます。リセット解除の具体例は W2 です。SoC は検証計画を参照しています。

| 図解 | 確認する記述 | 着想元 |
|---|---|---|
| [`KL-RTL-053`](guide/KL-RTL-053.md) | 符号なし加算を狭い中間信号に保存し、その後で幅を広げています。自己加算、部分選択、複数の書き込みは除きます。 | [adder.sv](https://github.com/kurochan001/kirima-db/blob/f63a42f8ada315ab176bd36047e51a96472a99b1/samples/material/adder.sv#L3-L6) |
| [`KL-RTL-054`](guide/KL-RTL-054.md) | 動的な条件式で片側がすべて Z のリテラルなのに、代入先が 2 値です。明示的な 2 値キャストは除きます。 | [kirimaspice](https://github.com/kurochan001/kirimaspice/blob/7c84adfe675edef0506dd88106bfdd05e919edf7/docs/MIXED_SIGNAL.ja.md#L77-L90) |
| [`KL-TB-021`](guide/KL-TB-021.md) | ブロッキング代入による更新が、遅延のない連続代入などを 1〜3 段経て、同じエッジで別の処理や直結した子に読まれます。 | [DMA](https://github.com/kurochan001/lsi-verification-handbook/commit/bfa9e79f793166c1bccf81d2bd208592d728e8cc) |
| [`KL-TB-022`](guide/KL-TB-022.md) | `$fopen` の成否を調べずにファイルを使用します。コンストラクタで開いたフィールドの同一クラス内での使用も調べます。分岐や他の手続き呼び出しをまたぐ追跡は控えます。 | [recorder](https://github.com/kurochan001/kirima-db/blob/f63a42f8ada315ab176bd36047e51a96472a99b1/samples/material/adder_tb.sv#L12-L34) |
| [`KL-TB-023`](guide/KL-TB-023.md) | `initial` がエッジを待ってリセットをブロッキング代入で解除します。同じエッジでリセットを判定する処理と名前・極性を照合します。 | [W2](https://github.com/kurochan001/kirimasim-bench/blob/b7fa802500d20eff0cac44a2159b1ba0537c25d2/workloads/w2/tb.sv#L99-L114) · [SoC](https://github.com/kurochan001/kirimasim-riscv-soc/blob/82ec50df3fbcc0159a53683efae229df5a63685b/docs/PLAN.ja.md#L13-L16) |
| [`KL-TB-024`](guide/KL-TB-024.md) | 親の単一の `initial` で、データの変化から基準エッジまでの時間が子の `$setup` より短くなっています。直結した 1 ビット変数、同じ時間尺度、定数の整数遅延が対象です。同時刻は除きます。 | [timing.sv](https://github.com/kurochan001/kirimasim-vscode/blob/3702485c3667a5ddff7551bec6cba7c36c3f84fa/test/fixtures/timing.sv#L3-L20) |
| [`KL-TB-025`](guide/KL-TB-025.md) | `null` と生成済みハンドルの混在するストリームを全要素分の幅に格納します。固定配列の定数範囲も扱い、有効分だけを詰める場合は除きます。 | [slang](https://github.com/kurochan001/slang/commit/03ba71723e28c2addb445f2fe2e202a8455275a1) |
| [`KL-UVM-022`](guide/KL-UVM-022.md) | `REG::` の `NO_REG_TESTS` を登録します。値が 0 でもリソースの存在で組込み試験が除外され得ます。単純なラッパーにも対応します。 | [UVM RAL](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-reg-sequences/README.ja.md#L107-L117) |
| [`KL-UVM-023`](guide/KL-UVM-023.md) | `run_phase` の最後の定数回ループで期待値を追加し、キューが 2 件以上のしきい値に達したときだけ 1 件を取り出し、直後に `drop_objection(this)` します。 | [uvm-builder](https://github.com/kurochan001/kirimasim-uvm-builder/blob/0c47506153e4876ed7e070e41a543b56800827d1/docs/testbench.ja.md#L149-L189) |
| [`KL-UVM-024`](guide/KL-UVM-024.md) | `fork` 内で同じシーケンサに異なる定数優先度を渡しています。直前に FIFO を設定した場合、または生成直後で既定の FIFO を確認できる場合に限ります。 | [UVM layering](https://github.com/kurochan001/lsi-verification-handbook/blob/51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9/examples/local-uvm-layering/README.ja.md#L152-L161) |

競合やセットアップ時間の助言は、静的に追える記述に限ります。実行順や物理タイミングは検証しません。UVM では別プロセスによる照合、条件付きの登録が実際に行われたか、実行時の仲裁設定は別途確認してください。

<a name="runtime"></a>

## 検証環境の動作漏れ

[評価と再現手順](../EVALUATION.ja.md#runtime) · [6 規則の設定例](../../examples/tb-runtime.toml)

すべて選択式の助言です。1 件ずつ調べるには `--profile tb --check KL-TB-027` のように指定します。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) です。

| 図解 | 確認する記述 | 根拠 |
|---|---|---|
| [`KL-TB-026`](guide/KL-TB-026.md) | `foreach` の本体で、走査中の配列自身に `delete`、`insert`、`push_*`、`pop_*` を呼びます。呼び出し後に `break` や `return` で抜ける形、別の配列、`q[i].delete()` のような要素側の操作は除きます。 | 12.7.3 |
| [`KL-TB-027`](guide/KL-TB-027.md) | 同じプロセスで `join_none`、`join_any`、`disable fork` がこの順に並び、先に起動した処理まで止めます。競争の部分を別の `fork…join` で囲む形と、直後に `$finish` などで終える形は除きます。 | 9.3.2、9.6.3 |
| [`KL-TB-028`](guide/KL-TB-028.md) | 一度だけ `new` したハンドルを、ループ内で `randomize()` しながら `mailbox` やキューに繰り返し渡します。ループ内の生成・代入・時間制御・タスク呼び出しがあれば除きます。 | 8.12、15.4.3 |
| [`KL-RAND-005`](guide/KL-RAND-005.md) | `$random % 10` のような符号付きの剰余が負になります。`{$random}`、`$urandom`、符号なしの除数は除きます。 | 11.4.3、11.8.1、20.14 |
| [`KL-SVA-017`](guide/KL-SVA-017.md) | `disable iff` の極性が、同じモジュールの `always_ff` の非同期リセットと逆です。通常動作の間、検査が無効になります。`rst_n !== '0` のような定数との比較も調べます。 | 9.2.2.4、11.8.2、16.12 |
| [`KL-COV-011`](guide/KL-COV-011.md) | 生成された covergroup にサンプリングイベントがなく、解析した全ソースに `sample()` の呼び出しもありません。 | 19.3、19.8 |

`KL-COV-011` は検証環境全体を解析する構成で使います。`sample()` を呼ぶファイルが欠けていると誤って指摘します。`KL-SVA-017` は同期リセット、インターフェースから参照するだけのリセット、階層をまたぐ接続の極性を判定しません。`KL-TB-026`〜`028` と `KL-COV-011` は `uvm_pkg` の内部を対象にしません。

<a name="soc"></a>

## RISC-V SoC の割り込み、CPU 接続と検証モニタ

[実例と再現手順](../EVALUATION.ja.md#soc) · [割り込み](../../examples/rtl-riscv.toml) · [0.7.5 VM](../../examples/rtl-kirimasim-075.toml) · [TB・SVA](../../examples/tb-riscv.toml)

すべて選択式の助言です。`--profile tb --check KL-TB-029` のように 1 件ずつ選べます。タイマと PLIC は一致時の仕様が逆になるため、別の ID で報告します。

| 図解 | 確認する記述 | 検証例 |
|---|---|---|
| [`KL-RTL-055`](guide/KL-RTL-055.md) | 1 ビットの `timer_irq` または `mtip` を符号なし 64 ビットの `mtime` と `mtimecmp` から作ります。期限と一致した時点から保留する `>=` が必要です。 | [Ibex](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/timer_tb.sv#L38-L47) |
| [`KL-RTL-056`](guide/KL-RTL-056.md) | 選択信号を作る `always_comb` が選択結果も別変数に読み出し、他方が既定値を条件付きで上書きします。kirimasim 0.7.5 VM の非収束例に限定した助言です。 | [CVA6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/vector_repro.sv#L7-L21) |
| [`KL-RTL-057`](guide/KL-RTL-057.md) | PLIC の通知を同幅の符号なし優先度としきい値から作ります。優先度が等しい場合は通知しないため `>` が必要です。 | [PLIC](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/cva6/io_devices.svh#L52) |
| [`KL-TB-029`](guide/KL-TB-029.md) | `cvxif_req_o` を開放し、スカラーの `compressed_ready` と `issue_ready` を持つ `cvxif_resp_i` の packed struct 全体を 0 に固定しています。未対応命令にも拒否応答が必要か確認します。 | [CV-X-IF](https://github.com/kurochan001/kirimasim-riscv-soc/commit/49704d4a52aa0a4586cee9a3ab94d76f23c6b903) |
| [`KL-TB-030`](guide/KL-TB-030.md) | `always` と並行アサーションが同じエッジで同じ信号を監視します。不一致で即座に `$finish` すると、失敗時の報告前に終了し得ます。モジュール内の `#0` も対象です。 | [soc_tb](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/soc_tb.sv#L60-L72) |
| [`KL-SVA-018`](guide/KL-SVA-018.md) | 1 サイクル固定応答を検査する一対のうち、受理後の応答、または未受理後の無応答だけを検査しています。接頭辞が共通の `req`、`gnt`、`valid` を対象にクロックと無効化条件を照合します。 | [M6](https://github.com/kurochan001/kirimasim-riscv-soc/blob/6156193a676473f1da41e8eac26a6f68a2cfa229/sim/ibex/verification.svh#L139-L147) |

`055` と `057` は遅延のない連続代入とネット宣言の単一比較を調べます。左右を入れ替えた比較や単純な許可信号との論理積も扱います。PLIC の信号名は `source_priority`、`uart_priority`、`irq_priority`、`plic_priority` と、`threshold_value`、`threshold`、`m_threshold`、`s_threshold`、`plic_threshold` の組です。通知先は `machine_irq`、`supervisor_irq`、`plic_irq`、`meip`、`seip` です。両規則とも入力の `_i` と出力の `_o` を許容します。

`KL-RTL-056` だけは版固有の互換性検査です。実際の収束や回路の閉路は判定しません。`KL-SVA-018` は単純な `|=>` 形式を照合します。可変レイテンシ、複数の未完了要求、別モジュールでの照合には適用範囲を見直してください。

<a name="handbook"></a>

## LSI 検証手引きの検証結果から得た検査

[実例と再現手順](../EVALUATION.ja.md#handbook) · [RTL](../../examples/rtl-handbook.toml) · [TB](../../examples/tb-handbook.toml) · [Verilator](../../examples/tb-verilator.toml) · [Yosys](../../examples/tb-yosys.toml)

すべて選択式の助言です。回帰試験が合格していても残っていた不具合と、ツールがエラーにしない誤りを対象にしました。

| 図解 | 確認する記述 | 検証例 |
|---|---|---|
| [`KL-RTL-058`](guide/KL-RTL-058.md) | リセットでしか戻らない通し番号を配列に保存し、2 要素の大小で順序を決めています。番号が一巡すると新しい項目が古いと判定されます。 | [AXI 並べ替え](https://github.com/kurochan001/lsi-verification-handbook/commit/980d87cea08fcfe1c9522c309f130363b19db5f3) |
| [`KL-RTL-059`](guide/KL-RTL-059.md) | 定数回のループが配列の一部だけを読み、書き込みの添字はその外も指せます。添字を比較する箇所がない場合に限ります。 | [性能計測](https://github.com/kurochan001/lsi-verification-handbook/commit/45f853d93a9cd7a8a6976bd0c51b14ac0d35842f) |
| [`KL-RTL-060`](guide/KL-RTL-060.md) | 連続代入、ネット宣言、`always @*` から呼ぶ関数が、引数以外の変化する信号を読んでいます。 | [スキャン回路](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-scan-atpg/rtl/scan_logic.sv#L13-L22) |
| [`KL-RTL-061`](guide/KL-RTL-061.md) | `always @*` が読む信号がすべて宣言時の初期値を持ち、初期値のない 4 値の出力を決めています。 | [8b/10b](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-linecode-8b10b) |
| [`KL-RTL-062`](guide/KL-RTL-062.md) | `pready` の連続代入が、レジスタのリセット中に 0 と確定しません。リセットを判定する手続きが `pready` で転送を受け付ける場合に調べます。 | [APB](https://github.com/kurochan001/lsi-verification-handbook/commit/0c037651409e49317409a4bbba2622878dbd89c5) |
| [`KL-TB-031`](guide/KL-TB-031.md) | インスタンスの 4 値出力を大小比較し、真のときだけ不合格にします。同じ出力の X を別に調べていない場合に限ります。 | [活性化関数](https://github.com/kurochan001/lsi-verification-handbook/commit/3dfd03a9cd96391a17005cd4d36efecbdf35bc49) |
| [`KL-TB-032`](guide/KL-TB-032.md) | 数値で幅を書いたベクタを、パラメーターと共に増える添字で選び、現在の構成で上端に届いています。 | [MXFP4](https://github.com/kurochan001/lsi-verification-handbook/commit/7cc489cf593dc71090f0cc595aa260e86130154d) |
| [`KL-SVA-019`](guide/KL-SVA-019.md) | Verilator 5.052 または 5.054 が受理し、規格と異なる結果を出したシーケンスの形です。実測した 6 種類に限ります。 | [SVA の記録](https://github.com/kurochan001/lsi-verification-handbook/blob/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-sva-patterns/probes/eval.sv) |
| [`KL-SVA-020`](guide/KL-SVA-020.md) | 手続き内の即時 `assert`、`assume`、`cover` がインスタンス内の信号を階層名で読んでいます。Yosys 0.70 では駆動元のない線になります。 | [レジスタの証明](https://github.com/kurochan001/lsi-verification-handbook/tree/81480a8a83a6ce6660d64795eb1ca3ef5bddae85/examples/local-register-formal) |
| [`KL-COV-012`](guide/KL-COV-012.md) | レジスタのリセットだけ、またはリセットから解除への変化だけで成立する cover です。 | [起動時のリセット](https://github.com/kurochan001/lsi-verification-handbook/commit/05e957ff9eb4c7dcbbc89bd0ee2a6a6bc79fc179) |

`KL-RTL-058` と `KL-RTL-059` は、不具合が起きる値まで実際に到達するかを判定しません。別の仕組みで番号や添字を制限している場合は、その検査を確認してください。`KL-RTL-062` は AMBA APB の規定ではなく、転送を失わないための設計方針です。

`KL-SVA-019` と `KL-SVA-020` は特定のツールと版で測った結果です。CLI はシミュレータの種類や版を判別しません。`KL-TB-031` は等号の比較を扱わないため、[`KL-TB-001`](guide/KL-TB-001.md) と併用してください。

<a name="semantics"></a>

## 言語仕様で決まる値と実行順

[評価と再現手順](../EVALUATION.ja.md#semantics) · [RTL の 1 規則](../../examples/rtl-semantics.toml) · [TB の 10 規則](../../examples/tb-semantics.toml)

文法は正しくても、規格どおりに動かすと書いた人の予想と違う結果になりやすい記述を調べます。すべて選択式の助言です。1 件ずつ調べるには `--profile tb --check KL-TB-035` のように指定します。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) です。

| 図解 | 確認する記述 | 根拠 |
|---|---|---|
| [`KL-RTL-063`](guide/KL-RTL-063.md) | 固定幅のストリーミング連結を、より広い固定幅の代入先に直接入れます。値は左詰めになり、下位側に 0 が入ります。動的なサイズのストリームと代入先は除きます。 | 11.4.14 |
| [`KL-TB-033`](guide/KL-TB-033.md) | 手続きやサブルーチンの中の静的変数が、初期値で変数、引数、`$time` などを読みます。評価は時刻 0 より前の一度だけです。定数、型やサイズの参照、`automatic` は除きます。 | 6.21、10.5 |
| [`KL-TB-034`](guide/KL-TB-034.md) | 静的なタスクや関数が自身を呼び、戻った後に共有の引数や変数を読みます。末尾の再帰、書き直してから読む変数、クラスのメソッドは除きます。 | 13.3.1、13.4.2 |
| [`KL-TB-035`](guide/KL-TB-035.md) | `initial` やタスクで変数に書き込み、時間を進めずに連続代入の結果を読みます。`<=` による書き込み、遅延付きの連続代入、`$strobe` と `$monitor` は除きます。 | 4.7、4.9.1 |
| [`KL-TB-036`](guide/KL-TB-036.md) | 遅延の式にある整数の除算で、展開後の余りが 0 になりません。割り切れる値、実数の除算、実行時に変わる値は除きます。 | 9.4.1、11.4.3 |
| [`KL-TB-037`](guide/KL-TB-037.md) | 遅延がそのモジュールの時間精度で表せず、丸められます。数値と時間リテラル以外の定数は、差が 1% 以上の場合だけ指摘します。時間単位の指定がなければ判定しません。 | 3.14.1 |
| [`KL-TB-038`](guide/KL-TB-038.md) | 終わらない `forever` を起動したまま `wait fork` を実行し、その先に文があります。ループを抜ける文、`disable`、`kill` がある形と、`wait fork` が最後の文である形は除きます。 | 9.6.1 |
| [`KL-TB-039`](guide/KL-TB-039.md) | 基底クラスの `new` から呼ばれるオーバーライドが、派生クラスのプロパティに書き込みます。後の初期化で値が失われます。派生クラスの `new` で設定し直す形は除きます。 | 8.7 |
| [`KL-TB-040`](guide/KL-TB-040.md) | クロッキングブロックと同じエッジを直接待ち、その直後に入力のクロッキング変数を読みます。`0(cb)`、`iff` 付きのエッジ、間に別の待機がある形は除きます。 | 14.10、14.13 |
| [`KL-RAND-006`](guide/KL-RAND-006.md) | 派生クラスが基底クラスと同じ名前の乱数変数を宣言し、基底クラスの制約が隠れた側だけに効きます。同名の制約で置き換えた場合と、`super.` で両方を関連付けた場合は除きます。 | 8.14、18.5.2 |
| [`KL-SVA-021`](guide/KL-SVA-021.md) | `assert property` の後件に上限のない `##[m:$]`、または末尾に `[->n]`、`[=n]` があります。応答がなくても失敗は報告されません。`strong`、明示した `weak`、`assume`、`cover` は除きます。 | 16.12.2 |

`KL-TB-036` と `KL-TB-037` は原因が異なります。前者は式の中で、後者は遅延を時間精度に合わせるときに端数を失います。`#(5 / 2.0)` のように書いても、精度が 1 ns なら `KL-TB-037` の対象です。`KL-SVA-021` は期限を決めない仕様でも指摘します。意図した検査なら `strong` または `weak` を明示してください。

<a name="suite-findings"></a>

## kirimasim-tests の修正履歴とツールの差から得た検査

[修正前後の比較と実行結果](../EVALUATION.ja.md#suite-findings) · [RTL の 4 規則](../../examples/rtl-suite.toml) · [TB の 7 規則](../../examples/tb-suite.toml)

[kirimasim-tests](https://github.com/kurochan001/kirimasim-tests) で実際に直したテストの誤りと、シミュレータの結果が規格と異なった記述を基にしています。すべて選択式の助言です。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) です。

| 図解 | 確認する記述 | 根拠と元の事例 |
|---|---|---|
| [`KL-RTL-066`](guide/KL-RTL-066.md) | `always_comb`、`always_latch`、`always @*` が変数を読んだ後で、同じ部分に代入します。その代入ではブロックが再実行されず、前回の値が残ります。右辺にある代入先自身、可変の添字、遅延のあるブロックは除きます。 | 9.2.2.2.1。[修正](https://github.com/kurochan001/kirimasim-tests/commit/4e9c592684e53cdfc414eaf2851132932348deaa) |
| [`KL-RTL-067`](guide/KL-RTL-067.md) | 型のないパラメーターに入れた `'1`、`'x`、`'z` を、1 ビットより広い式や代入先で使います。型や範囲のある宣言と `'0` は除きます。 | 5.7.1、6.20.2。[解釈の台帳](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/interpretation-splits.md) |
| [`KL-RTL-068`](guide/KL-RTL-068.md) | Icarus Verilog 13.0 が誤計算する 2 種類の形です。符号付き要素の `>>>=`、`/=`、`%=` と、配列の typedef を重ねた次元を調べます。 | 7.4、11.4.1。[差の記録](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md) |
| [`KL-RTL-069`](guide/KL-RTL-069.md) | Verilator 5.052 と 5.054 が誤計算する 2 種類の形です。サイズのない大きな 10 進数と、端数のあるストリームの展開を調べます。 | 5.7.1、11.4.14.3。[差の記録](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052) |
| [`KL-TB-047`](guide/KL-TB-047.md) | 終わらないクロックがあり、解析したソースのどこにも `$finish` などの終了の指示がありません。呼び出しに到達できるかは調べません。 | 4.4、20.2。[#4](https://github.com/kurochan001/kirimasim-tests/issues/4)、[#90](https://github.com/kurochan001/kirimasim-tests/issues/90) |
| [`KL-TB-048`](guide/KL-TB-048.md) | 時間を進めずに信号を続けて変え、同じモジュールの別の処理がその途中の値やエッジの回数を待っています。 | 4.6、9.4.2、9.4.3。[#109](https://github.com/kurochan001/kirimasim-tests/issues/109) |
| [`KL-TB-049`](guide/KL-TB-049.md) | クロッキング変数に `<=` で代入した直後、または出力スキューとちょうど同じ時間の後に、元の信号を読みます。 | 14.16。[#42](https://github.com/kurochan001/kirimasim-tests/issues/42) |
| [`KL-TB-050`](guide/KL-TB-050.md) | Icarus Verilog 13.0 が規格と異なる動作をする 5 種類の形です。仮想メソッド、キュー、`disable fork`、文字列の比較を調べます。UVM を含む入力は除きます。 | 7.10.1、8.20、9.6.3。[差の記録](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md) |
| [`KL-TB-051`](guide/KL-TB-051.md) | Verilator 5.052 と 5.054 が規格と異なる動作をする 4 種類の形です。`$fatal` の後の `final`、カバーグループの `stop()` と、`KL-RTL-069` の 2 種類を調べます。 | 9.2.3、19.8。[差の記録](https://github.com/kurochan001/kirimasim-tests/blob/2cfa1a574c7b8f8f86607cc4982628e5c4c3922c/docs/simulator-differences.md#verilator-5052) |
| [`KL-TB-052`](guide/KL-TB-052.md) | `program` にただ一つある `initial` が `fork … join_none` で終わります。起動した処理も `program` と同時に終わります。 | 24.3 |
| [`KL-TB-053`](guide/KL-TB-053.md) | `void'($cast(…))` で失敗を示す戻り値を捨てています。同じ処理で代入先を `null` と比べる場合は除きます。 | 6.24.2、8.16。[#47](https://github.com/kurochan001/kirimasim-tests/issues/47) |

ツールの名前が付いた 4 規則は、実測した形と版に限った助言です。CLI はシミュレータの種類や版を判別しないので、使うツールの規則だけを選んでください。大きな設計で一つの形だけを調べる場合は、JSON の `evidence.form` で絞り込めます。

<a name="uvm-suite"></a>

## kirimasim-uvm-tests で見つかった UVM ライブラリの動作

[評価と再現手順](../EVALUATION.ja.md#uvm-suite) · [7 規則の設定](../../examples/tb-uvm-suite.toml)

[kirimasim-uvm-tests](https://github.com/kurochan001/kirimasim-uvm-tests) は IEEE 1800.2-2020 から期待値を導き、複数の UVM ライブラリで実行しています。ここに挙げる規則は、その結果で分かった違いに基づきます。すべて選択式です。1 件ずつ調べるには `--profile tb --check KL-UVM-026` のように指定します。`KL-TB-054` は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) の文法にない記述なので警告です。6 件の `KL-UVM` は助言です。記述は正しいものの、Accellera UVM 2020.3.2 が [IEEE 1800.2-2020](https://standards.ieee.org/ieee/1800.2/7567/) の節のとおりに動きません。

| 図解 | 確認する記述 | 根拠 |
|---|---|---|
| [`KL-TB-054`](guide/KL-TB-054.md) | `(this.r).owner` のように、括弧で囲んだ式からプロパティや構造体のメンバーを選びます。`(x).get()` のようなメソッド呼び出しは除きます。ライブラリ内の記述も調べるため、`uvm_pkg` 内で展開したマクロは `--external-dir` で外部として区別できます。 | 1800-2023 A.8.4、A.8.5 |
| [`KL-UVM-025`](guide/KL-UVM-025.md) | `uvm_pkg` 外のクラスが、`uvm_pkg` 内の基底クラスにある virtual でないメソッドと同じ名前のメソッドを宣言します。基底クラスのハンドルから呼ぶと、ライブラリのメソッドが実行されます。static、local、組み込みメソッド、コンストラクタ、マクロが宣言するメソッドは除きます。 | C.2.4.4.7、C.2.4.4.8、5.5.2.9、5.5.2.10 |
| [`KL-UVM-026`](guide/KL-UVM-026.md) | 同じ文の並びで、重大度と ID ごとの上書き・動作・詳細度を設定した後に、同じオブジェクトの `reset_report_handler()` を呼びます。Accellera 2020.3.2 はこれらの設定を保持します。途中で代入したオブジェクトは追跡をやめます。 | 6.3.7、6.3.8.3 |
| [`KL-UVM-027`](guide/KL-UVM-027.md) | `uvm_component::end_of_elaboration_phase` の上書きで、直接または同じオブジェクトのメソッドを通じて `uvm_report_error` を呼びます。Accellera 2020.3.2 はフェーズの開始時にエラー数を数えるため、実行が続きます。`super` の呼び出しと、定数で無効と分かる分岐は除きます。 | F.7.3.6 |
| [`KL-UVM-028`](guide/KL-UVM-028.md) | `uvm_reg_cbs::encode` または `decode` を上書きします。Accellera 2020.3.2 は各コールバックにコピーを渡し、結果を捨てます。 | 18.11.2.7、18.11.2.8 |
| [`KL-UVM-029`](guide/KL-UVM-029.md) | `uvm_mem_mam` の `THRIFTY` または `NEARBY` を参照します。Accellera 2020.3.2 の既定の割り当てポリシーは `mode` と `locality` を読みません。 | 18.12.2.1、18.12.2.2 |
| [`KL-UVM-030`](guide/KL-UVM-030.md) | `uvm_run_test_callback::pre_abort` を上書きします。Accellera 2020.3.2 は、コンポーネントの `pre_abort` より先にこれを呼びます。 | F.7.3.2 |

解析するライブラリを読むのは `KL-UVM-025` だけです。そのライブラリがメソッドを virtual と宣言していれば指摘しません。残る 5 件は、宣言から動作が分からないため、どのライブラリでも同じ記述を指摘します。指摘はライブラリの動作を示すもので、利用者の記述の誤りではありません。使うライブラリが節のとおりに動く場合や、記述がその違いに依存しない場合は、waiver に記録してください。KL-UVM の 6 件は `uvm_pkg` 内の記述を調べません。

<a name="issues"></a>

## kirimasim の検証と Issue から得た記述

[評価と再現手順](../EVALUATION.ja.md#issues) · [RTL の 2 規則](../../examples/rtl-issues.toml) · [TB の 13 規則](../../examples/tb-issues.toml)

シミュレータ [kirimasim](https://github.com/kurochan001/kirimasim) の Issue、仕様書、回帰試験に現れた記述を調べます。文法が正しいもの、またはシミュレータによって扱いが変わるもので、どれも書く側で直せます。すべて選択式の助言です。1 件ずつ調べるには `--profile tb --check KL-TB-041` のように指定します。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) です。「記録」は、その記述が現れた Issue か仕様書の箇所です。仕様書は `be8c90c` に固定しています。

| 図解 | 確認する記述 | 根拠 | 記録 |
|---|---|---|---|
| [`KL-RTL-064`](guide/KL-RTL-064.md) | `always @*` や、エッジのない感度リストの処理が、入力を読んだ後に `#`、`@`、`wait` で待ちます。その間の変化では処理が始まりません。`#0`、待った後に読み直す信号、処理自身が書く変数は除きます。 | 9.4.2、9.4.5 | [#128](https://github.com/kurochan001/kirimasim/issues/128) |
| [`KL-RTL-065`](guide/KL-RTL-065.md) | 二つ以上の `always @*` が、モジュールの同じ変数を `for` のループ変数に使い、互いに起こし合うことがあります。ループ内やブロック内で宣言した変数と、クロックで始まる処理は除きます。 | 9.2.2.2.1、9.4.2.2 | [A6](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/UNSPECIFIED_BEHAVIOR.md#L90) |
| [`KL-TB-041`](guide/KL-TB-041.md) | タスクが自分の `input` 引数を `@` や `wait` で待ちます。引数は写しなので、呼び出し側の変化は届きません。タスク内で書く引数、ほかの信号を含む条件、ハンドル、`event` は除きます。 | 13.5.1、13.5.2 | [#1](https://github.com/kurochan001/kirimasim/issues/1) |
| [`KL-TB-042`](guide/KL-TB-042.md) | タスクが `output` か `inout` 引数に定数を書き、時間が進んだ後に別の定数で置き換えます。呼び出し側に渡るのは最後の値だけです。間で読む引数と、途中で終わる形は除きます。 | 13.5 | [回帰試験](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/tests/suite/sched/named_fork_disable_always_before_start_event.sv#L22) |
| [`KL-TB-043`](guide/KL-TB-043.md) | `always_comb`、`always_latch`、`always @*` が、クラスのハンドルや仮想インターフェースを通して変数を読みます。メンバーの変化では処理が始まりません。定数、オブジェクトの値を読まないメソッド、同じ処理で代入したハンドルは除きます。 | 9.2.2.2.1、25.9 | [#186](https://github.com/kurochan001/kirimasim/issues/186)、[#410](https://github.com/kurochan001/kirimasim/issues/410) |
| [`KL-TB-044`](guide/KL-TB-044.md) | 同時に実行されうるタスクが、自分自身か自分の中のブロックを `disable` で止めます。実行中のほかの呼び出しも終わります。モジュールやパッケージのタスクは、並行する二つの呼び出しが見つかる場合だけ報告します。 | 9.6.2 | [10.4](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/SCHEDULER_SPEC.md#L547) |
| [`KL-TB-045`](guide/KL-TB-045.md) | `while (!$feof(fd))` のループが最初の読み出しの結果を使わず、最後の行の後にもう一度回ります。結果や `$feof` を調べるループ、次の回のために最後で読むループ、空白文字で終わる `$fscanf` の書式は除きます。 | 21.3.4、21.3.8 | [$feof](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/SYSTEM_TASKS.md#L375) |
| [`KL-TB-046`](guide/KL-TB-046.md) | `initial` がクロックに最初の値を代入し、別の処理がそのエッジを待ちます。`x` からの変化もエッジに数えられます。宣言に初期値がある場合は除きます。 | 6.8、9.4.2 | [D2](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/UNSPECIFIED_BEHAVIOR.md#L159) |
| [`KL-RAND-007`](guide/KL-RAND-007.md) | `foreach` 制約が、走査中の配列を「ループ変数 ± 定数」の添字で読み、ループ変数の条件で端を除いていません。端の要素で `randomize()` が失敗します。 | 18.5.7.1、18.5.12 | [#211](https://github.com/kurochan001/kirimasim/issues/211) |
| [`KL-RAND-008`](guide/KL-RAND-008.md) | 制約が、ハンドルの null 検査と同じハンドルのメンバーを `&&` でつなぎます。null のとき、制約は外れずに `randomize()` が失敗します。`if`、`->`、`\|\|`、`soft` は除きます。 | 18.5.12 | [#179](https://github.com/kurochan001/kirimasim/issues/179)、[#212](https://github.com/kurochan001/kirimasim/issues/212) |
| [`KL-RAND-009`](guide/KL-RAND-009.md) | `dist` で `:=` を付けた範囲が全体の半分を超える重みを持つのに、書いた重みは別の項目以下です。重みが同じ範囲同士と、実行時に決まる重みは除きます。 | 18.5.3 | [#216](https://github.com/kurochan001/kirimasim/issues/216) |
| [`KL-RAND-010`](guide/KL-RAND-010.md) | 乱数の動的配列やキューのサイズに、下限だけがあり上限がありません。派生クラスや `randomize() with` で加える上限は分かりません。 | 18.4 | [kirima-randomize-size](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/RANDOMIZE_SPEC.md#L93) |
| [`KL-COV-013`](guide/KL-COV-013.md) | `ignore_bins` や `illegal_bins` が、ビンの値や遷移をすべて除きます。空のビンは集計から外れます。`iff` や `with` が付く除外と、実行時に決まる値は除きます。 | 19.5.5、19.5.6 | [除外の順序](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L98) |
| [`KL-SVA-022`](guide/KL-SVA-022.md) | `assert`、`assume`、`cover property` の直下に含意があり、パス動作が付いています。空成立でも動作が実行されます。`if` 文だけの動作と、空成立かパスの動作を止めた設計は除きます。 | 16.14.1、16.14.3、16.14.8、20.11 | [パス動作](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L35) |
| [`KL-SVA-023`](guide/KL-SVA-023.md) | 引数のない `$assertoff` か `$assertkill` がすべてのアサーションを止め、設計のどこにも再開の呼び出しがありません。条件付きの呼び出し、階層や種類を指定した呼び出し、`$finish` の直前の呼び出しは除きます。 | 20.11 | [制御タスク](https://github.com/kurochan001/kirimasim/blob/be8c90ca02191bbfe89e4eced58f8d7bee82401f/docs/spec/ASSERTION_COVERAGE_SPEC.md#L77) |

`KL-TB-043` は、仮想インターフェースで特に重要です。IEEE 1800-2023 の 25.9 節は、暗黙の感度リストに入るこの読み出しを認めておらず、エラーにするツールもあります。`KL-RAND-007` が見るのは、ループ変数の条件があるかどうかだけで、範囲の正しさは確かめません。`KL-RAND-009` は意図した分布でも指摘します。指摘に載る重みの合計を仕様と照合してください。

<a name="constant"></a>

## 定数と X で決まってしまう比較

[評価と再現手順](../EVALUATION.ja.md#constant) · [RTL の 2 規則](../../examples/rtl-constant.toml) · [TB の 1 規則](../../examples/tb-constant.toml)

公開コードで実例が見つかった 3 つの形です。どの記述も文法どおりですが、幅と X の規則により、値を変えても結果が変わらないか、書いたとおりの数になりません。すべて選択式の助言です。1 件ずつ調べるには `--profile rtl --check KL-RTL-070` のように指定します。節番号は [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) です。

| 図解 | 確認する記述 | 根拠 |
|---|---|---|
| [`KL-RTL-070`](guide/KL-RTL-070.md) | `~cnt == 0` のように、値を 0 で広げてから反転し、上位のビットだけで比較の結果が決まります。`&`、`\|`、`^`、`?:` とキャストを通る値も追います。結果が相手の値で変わる比較は除きます。 | 11.4.8、11.6.1。[実例](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/ptp_td_leaf.v#L914) |
| [`KL-RTL-071`](guide/KL-RTL-071.md) | `125_000_000 * 30` のような定数の計算が 32 ビットを超え、正確な値と変わります。広い幅で計算する式と、`1 << 31` や `2**32 - 1` のように下位 32 ビットへ正しい値が残るマスクは除きます。 | 5.7.1、11.6.1。[実例](https://github.com/alexforencich/verilog-ethernet/blob/77320a9471d19c7dd383914bc049e02d9f4f1ffb/rtl/arp.v#L50) |
| [`KL-TB-055`](guide/KL-TB-055.md) | `inside` の集合や `case … inside` の項目に、X の桁を含む定数か `'z` があります。全ビットが X か Z なら、どの値とも一致します。`?` で書いたマスクは除きます。 | 11.4.13、12.5.4。[修正の例](https://github.com/lowRISC/opentitan/commit/db7b58618a904a9223fce5dd40d64997b26fba4f) |

`KL-RTL-070` と `KL-RTL-071` は、インスタンスごとのパラメーターの値で調べます。幅が 32 ビット以上になる構成では `~cnt == 0` を指摘しません。`slang/shift-count-overflow` が報告するシフトは `KL-RTL-071` の対象外です。

<a name="experiments"></a>

## 同じエッジでの読み書き（実験・既定で無効）

[`--profile rtl --check KL-RTL-012`](guide/KL-RTL-012.md) は、同一モジュール内で同じ 1 ビット信号の同じエッジに起動する別のプロセスを調べます。書き手がブロッキング代入で変数を更新し、読み手がその変数から別の変数に代入する場合の助言です。両方が単一の無条件代入で、変数全体を同じ幅で直接転送し、各代入先の駆動元を一つと確定できる場合に限定します。

[最小例](../../tests/cases/transfer.sv)で、更新前の `stage` が 0、`d` が 1 なら、どちらが先に実行されるかで `q` に予約される値が 0 または 1 になり得ます。[IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 4.7 節を参照してください。前段の値を読む意図なら書き手をノンブロッキング代入にする案があります。同じ時刻内の他の読取りに影響し得るため、設計意図とレイテンシを確認してください。

逆エッジ、別の時計、書き手がノンブロッキング代入、同じプロセス内の転送は[対照例](../../tests/test_sequential.py)です。条件、遅延、部分選択、複数文、複数イベント、階層越しの転送は未判定です。実際の順序や不具合の発生を断定しません。固定 2 案件の RTL 単独解析では追加指摘 0 件でした。

## 非同期リセットの代入先（実験・既定で無効）

[`--profile rtl --check KL-RTL-013`](guide/KL-RTL-013.md) は、`always_ff` の非同期リセット側で通常側のレジスタの一部だけに代入する場合、残りの各レジスタを通常側で示します。[最小例](../../tests/cases/reset.sv)ではリセット中に `valid` だけをクリアします。`valid` が立つまで下流が `q` を参照しない設計なら、データ部のリセットを省く意図を確認できます。自動で代入は追加しません。

クロックとリセットは相異なる 1 ビットの信号で、先頭の `if` がリセットのエッジに対応する形（`rst`、`!rst_n`、`~rst_n`）に限定します。各分岐は単一プロセスが駆動する変数全体へのノンブロッキング代入で、リセット値は X/Z を含まない定数とします。入れ子の条件、初期値付きの代入先、部分選択、同期リセット、別プロセスの利用条件は未判定です。[対照例](../../tests/test_sequential.py)と [IEEE 1800-2023](https://standards.ieee.org/ieee/1800/7743/) 9.2.2.4 節を参照してください。全レジスタへのリセットを言語要件とは扱いません。

## objection を解放する前の return（実験・既定で無効）

[`--profile tb --check KL-UVM-003`](guide/KL-UVM-003.md) は、`uvm_pkg::uvm_component` 派生クラスの `run_phase` で、`phase.raise_objection(this)`、`if (stop_now) return;`、`phase.drop_objection(this)` の 3 文が並ぶ場合に、解放を飛ばす `return` を示します。[最小例](../../tests/cases/objection.sv)では `stop_now` が真の経路で誰が解放するかを確認します。他の処理が引き受けない場合は、開始前に戻るか、戻る前に解放する案があります。

同じ `uvm_phase` 仮引数への呼び出し、既定の説明と回数 1、同じインスタンスの可変 1 ビットメンバーを条件にした直接の分岐に限定します。別オブジェクト、別の phase、ラッパー、入れ子の分岐、並列処理、他メソッドでの解放は未判定です。実行時の分岐到達や停止を断定しません。[対照例](../../tests/test_objection.py)に加え、Accellera UVM 2020.3.2 の `uvm_phase.svh` と `uvm_component.svh` の宣言でも最小例の検出を確認しました。

## 条件分岐の後で代入前の値を読む（実験・既定で無効）

[`--profile rtl --check KL-RTL-014`](guide/KL-RTL-014.md) は、`always_comb` の先頭に `else` なしの条件付き代入があり、その後に同じ変数を無条件で代入する場合を調べます。[最小例](../../tests/cases/conditional.sv)では `en` が 0 のとき `y = d` を飛ばし、`y = y ^ mask` で左辺の更新前に右辺の `y` を読みます。最初の読み出しを示し、条件、飛ばした代入、この経路で最初に実行する代入を関連位置に記録します。例えば無効時の値を 0 にしたい場合は、どの演算の前に 0 を代入するかによって出力が変わる点に注意してください。

対象は 1 ビットの単純な条件と、変数全体へのブロッキング代入です。右辺は名前・整数リテラル・ビット演算の範囲で追います。先行する既定代入、追加の分岐、関数、部分代入は未判定です。最後まで代入がない場合は元のラッチ診断を残します。条件が実際に 0 になることや回路の故障は断定しません。[個別の対照試験](../../tests/test_optional.py)と[組合せ試験](../../tests/test_paths.py)を参照してください。
