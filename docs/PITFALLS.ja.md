# 見落としやすい記述の検査状況

[English](PITFALLS.md) · [開発計画](PLAN.ja.md) · [README](../README.ja.md)

**開発版 `0.1.0-dev` · 2027-01-02**　この文書の 01〜29 は[最初の 4 規則](PLAN.ja.md#2-最初に試す四つの診断)に関連する事例番号です。現行の [188 規則の図解](rules/guide/README.md#families)や[設定例 34 件](CONFIG.ja.md#check-sets)から、後から追加した検査も選べます。

## どの検査を使うか

| 項目 | 現在の扱い | 指定方法 |
|---|---|---|
| 01〜09 | slang の診断、幅や初期化の補足、暗黙の組み合わせ回路の代入漏れ | [`rtl` の既定検査](rules/README.ja.md#rtl-defaults) |
| 10〜18 | 初期値と駆動元、代入順、X の扱い、記述規約など | [`KL-RTL-004`〜`010` と tidy](rules/README.ja.md#rtl-options)。通常の連結の `unsized-concat` は既定 |
| 19〜20 | 乱数生成の結果の未使用とループ変数の参照 | `tb` で既定。明示破棄は `--tidy NoVoidCastOfRandomize` |
| 21〜27 | task、クラス、ワイルドカード比較、時間単位、階層参照 | [`KL-TB-004`〜`009`](rules/README.ja.md#tb-options)。25 は `--time-order`、26 と 27 は同じ規則 |
| 28 | 乱数だけで駆動する cross の一部 | [`--check KL-COV-001`](rules/README.ja.md#coverage) |
| 29 | 実行環境に依存するため保留 | 汎用規則なし |

## 小さな例で比較した結果

`pyslang 12.3.0` の既定設定で、下の各モジュールを個別に解析しました。各例で新しい `Compilation` に構文木を一つ追加し、`getRoot()` の後に `getAllDiagnostics()` を取得します。続いて `AnalysisManager` のインスタンスで `analyze(compilation)` を実行し、`getDiagnostics()` を取得します。対照例は表に示した箇所だけを置き換えて再解析します。

```systemverilog
module clip(input logic [8:0] word, output logic [7:0] octet);
  assign octet = word;
endmodule

module hold(input logic en, d, output logic q);
  always_comb if (en) q = d;
endmodule

module snap(input logic a, b, output logic y);
  logic tmp = a ^ b; assign y = tmp;
endmodule

module gen;
  class packet; rand bit data; endclass
  packet p;
  initial begin p = new(); p.randomize(); end
endmodule

module launch;
  initial for (int k=0; k<3; k++) fork $display(k); join_none
endmodule

module choose(input logic s, a, b, output logic y);
  always_comb if (s) y = a; else y = b;
endmodule
```

| 例 | コンパイル時 | 追加解析時 | 対照例での変更 |
|---|---|---|---|
| 01 `clip` | `width-trunc` 1 件 | 0 件 | 右辺を `word[7:0]` にする |
| 08 `hold` | 0 件 | `inferred-latch` 1 件 | 本体を `always_comb begin q = 0; if (en) q = d; end` にする |
| 09 `snap` | `static-init-value` 2 件 | 0 件 | `logic tmp` を `wire tmp` にする |
| 19 `gen` | `unused-result` 1 件 | 0 件 | 呼び出し文を `if (!p.randomize()) $fatal(1);` にする |
| 20 `launch` | 0 件 | `fork-loop-var` 1 件 | ループ本体を `begin automatic int n=k; fork $display(n); join_none end` にする |
| 12 `choose` | 0 件 | 0 件 | 本体を `always_comb y = s ? a : b;` にする |

上の表は pyslang の API ごとの件数です。対照例と `gen` の明示破棄 `void'(p.randomize());` は両段階で 0 件でした。

### 現在の CLI での結果

同じモジュールを一つずつ slang `9ab65473` を使う開発版 CLI で再確認しました。`clip`、`hold`、`snap`、`choose` は `rtl`、`gen`、`launch` は `tb` です。

| 入力 | 追加指定なしの結果 | 終了値 |
|---|---|---|
| `clip`、`hold` | それぞれ `slang/width-trunc`、`slang/inferred-latch` が 1 件 | 1 |
| `snap` | 2 件の元診断を `KL-RTL-002` 1 件に集約 | 1 |
| `gen`、`launch` | それぞれ `slang/unused-result`、`slang/fork-loop-var` が 1 件 | 1 |
| `choose`、明示破棄、上の対照例 6 件 | 指摘なし | 0 |

明示破棄に `--tidy NoVoidCastOfRandomize` を指定すると助言が 1 件出ます。助言だけなら終了値は 0 です。

- `hold` と `launch` は追加解析で検出できます。条件文に `else` がない、ループに `fork` がある、という形だけで独自の警告を追加すると対照例にも当たります。
- `snap` は `a` と `b` の両方の参照位置を残します。初期化時の値が未確定なことと、以後の変化に追従しないことは別々に説明します。
- `choose` に `--check KL-RTL-006` を指定すると助言が 1 件、対照例は 0 件です。`s=X, a=1, b=0` のとき、`if` は 0 を、対照例は X を代入します。期待する X の扱いは設計者が判断します。

## 検査対象と対照例

比較対象は slang `9ab65473` の[診断一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/scripts/diagnostics.txt)、[追加解析 API](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/include/slang/analysis/AnalysisManager.h#L145-L155)、[slang-tidy の一覧](https://github.com/kurochan001/slang/blob/9ab65473c609d8795d266ed3d085b7756dca42c5/tools/tidy/CMakeLists.txt#L5-L59)です。以下の表には、現在の検出範囲を広げる際に確認する条件も含みます。

### P2　RTL の接続・型・駆動

| 番号 | 確認すること | 利用する情報・診断候補 | 対照例・判定の境界 |
|---|---|---|---|
| 01 | 代入時に幅が変わる | `width-trunc` / `width-expand` と変換前後の幅 | 明示的な切り出しは暗黙の切り捨てに含めない |
| 02 | ポート接続時に幅が変わる | `port-width-trunc` / `port-width-expand` とインスタンスのパラメータ | 同じモジュールを幅一致と不一致の 2 構成で展開し、後者だけを示す |
| 03 | 算術・比較で符号が変わる | `sign-conversion` / `sign-compare`、変換前の両辺と実効型 | 同じ符号に明示変換した式と比較。部分選択後のシフトは `KL-RTL-001` で扱う |
| 04 | 未宣言名からネットが生じる | `implicit-net` と生成位置 | 明示宣言したネットは除外。暗黙ネット禁止時のエラーは保持 |
| 05 | 出力の全部または一部に駆動がない | `CheckUnused` の有無で `undriven-port` / `partially-undriven-port` と駆動範囲を比較 | 子の出力が駆動する場合を含める。解決できないブラックボックスは未判定 |
| 06 | 入力ポートを内部で駆動する | `InputPortAssign` / `port-coercion`、実際のポート種別と書き込み位置 | 変数への代入と解決可能なネットへの追加駆動を分ける |
| 07 | 変数の同じ部分を複数箇所で駆動する | `mixed-var-assigns` / `multiple-always-assigns` と重なる範囲 | 重ならない固定範囲、解決可能な三態ネット、無効な generate 分岐を除く |
| 08 | 組み合わせ回路で代入されない経路がある | `inferred-latch` と未代入の経路 | 先行する既定代入、全経路での代入、意図した `always_latch` を区別 |
| 09 | 変数の宣言時初期化が信号の変化に追従しない | `static-init-value` / `static-init-order` に加え、非定数参照と後続の駆動を調べる | ネットの宣言代入、定数初期化を除く。他に駆動があれば 10 へ |

### P2　RTL の追加検査と移植性

| 番号 | 確認すること | 候補と対照例 |
|---|---|---|
| 10 | 初期化された変数に別の駆動がある | 宣言と `always_ff`、`always_comb`、`always_latch`、連続代入の位置を対応付ける。合成方針を確認し、07 と同じ駆動の組なら統合 |
| 11 | `always_comb` で代入前に自分の値を読む | 同じ変数の読み書きの順序を見る。`y = 0; y = y ^ x;` は除外。複数経路にまたがる場合は P7 |
| 12 | 4 値条件の `if` で X/Z が見えにくくなる | 同じ出力を選ぶ 2 分岐で具体例を提示。2 値条件や両枝の値が同一の例は除く |
| 13 | `casex` が不明値を無視する | tidy の `NoCaseX` と比較。`case` は除外し、意図的なマスクの方針を確認 |
| 14 | `always_ff` で状態をブロッキング代入する | tidy の `AlwaysFFBlocking` と比較。プロセス内だけの一時変数を除く規約で試す |
| 15 | 入力のネット・変数種別が省略されている | 実効種別と宣言を表示。明示的な `wire` / `var`、`inout` は対象外 |
| 16 | 昇順の packed 範囲でビット順を取り違える | 宣言の左右端と接続先の方向を表示。unpacked 配列や昇順を採用した規約は除く |
| 17 | ビット連結と代入パターンを取り違える | packed 構造体などで `{...}` の区切りとフィールド幅のずれを示す。`'{...}`、単純なベクタ、要素数だけの一致は除く |
| 18 | 連結内のリテラルに幅指定がない | `unsized-concat` を通常の連結とストリーミング連結で比較。幅指定済みの値と単一ビットの `'0` を区別 |

### P3　テストベンチ・クラス・移植性

| 番号 | 確認すること | 候補と対照例 |
|---|---|---|
| 19 | `randomize()` の成否を捨てる | 呼び出し文は `unused-result`、明示破棄は任意の `NoVoidCastOfRandomize`。分岐・検査関数に渡した結果は除く。即時アサーションへの依存は `KL-RAND-001` |
| 20 | `fork` の子プロセスがループ変数を直接読む | `fork-loop-var` と名前解決で `join_none` / `join_any` を確認。起動前に反復ごとに退避した値と、変数を参照しない子は除く |
| 21 | 同時呼び出しで task の引数が共有される | 実効寿命が static のモジュール内 task に限定。引数なし、automatic、クラスメソッドを除き、並行実行の確定は P7 |
| 22 | 基底クラスの非 virtual メソッドが隠れる | 継承階層と呼び出し側のハンドル型を示す。virtual なオーバーライド、コンストラクタは除く |
| 23 | 未代入のクラスハンドルを参照する | `unassigned-variable` とメンバーアクセスを照合。初期化済み、未使用、外部から代入可能な場合に null と断定しない |
| 24 | `==?` / `!=?` で左右の X/Z の扱いを取り違える | 右辺がマスクになることを示す。既知の 2 値データと意図した右辺パターンは除く。`KL-TB-001` の `!=` とは分ける |
| 25 | 時間単位・精度がコンパイル順で変わる | 同じ遅延を 2 構成で比較。ローカル宣言がないだけでは警告せず、実効値と設定元を示す |
| 26 | 階層をまたぐ `force` の対象を誤る | 解決先と階層を示す。ローカルの対象は除く。実行時の解除漏れまで断定しない |
| 27 | `force` の先頭が所属モジュール名と一致する | 26 に解決先の注意を添える。接頭辞を外した際の対象を確認できない場合は短縮を勧めない |

### P4　カバレッジと実行環境

| 番号 | 確認すること | 候補と対照例 |
|---|---|---|
| 28 | cross の全軸が乱数だけに依存する | 全軸の駆動を `$urandom` 系まで追えた場合に限り、シード依存を説明。制御可能な軸、明示的な bin 選択、追跡不能な駆動は除く。未達や到達不能は実行・証明で確認 |
| 29 | `build_phase` で生成する `uvm_analysis_imp` の接続 | **汎用規則への採用は保留。** 対象の実装と版を固定し、生成時期だけを変えて送信数と受信数を比較できた場合に限り、環境別の互換性情報として扱う |

## 採用の条件

- **規則ごとに 3 例以上。** 検出、非検出、境界の各例について、構成、元の診断、統合後の件数、主位置と関連位置、重大度を固定します。誤検出、検出漏れ、重複があれば既定では有効にしません。
- **同じ原因と別の原因を区別。** 01 の幅変換を複数の検査が報告しても同じ変換なら 1 件です。4 ビットの `v` と 8 ビットの `y` で `assign y = {v, 2};` を検査し、18 の幅未指定と 01 の切り捨てを両方検出したときは別々に残します。対照例は `assign y = {v, 4'd2};` です。
- **無効化の前後を比較。** 選択式の検査は既定で無効です。助言を追加しても元の警告やエラーの重大度は維持します。例えば 07 で解析器が連続代入と手続き代入の競合をエラーにした場合、補足説明を無効にしても元のエラーを残します。要求した解析の失敗が合格に変わった場合も試験失敗です。
- **P3 の試用版判定。** 最初の 4 規則の検出・非検出を CI で確認します。優先 11 項目（01〜09、19〜20）はそれぞれ、既存診断を使用、説明を追加、独自検査を実装、保留のいずれかと理由を記録します。保留中の検査は対応済みの一覧に含めません。
