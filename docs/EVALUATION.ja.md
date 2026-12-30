# 固定版プロジェクトでの試行

[English](EVALUATION.md) · [開発計画](PLAN.ja.md) · [規則票](rules/README.ja.md)

2026-12-30、macOS arm64、Release ビルド、slang `9ab65473` で測定しました。静的解析の完了と件数の確認です。シミュレーション、DPI の実行、正誤の全件レビューは行っていません。

| 対象 | トップ | プロジェクト | 外部 UVM | 実時間 | 最大常駐メモリ |
|---|---|---:|---:|---:|---:|
| [UVM テンプレート](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | `tb_top` | 1,438 | 1,153 | 0.30 秒 | 211 MiB |
| [DDR](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | `tb_ddr_mc` | 1,105 | 1,153 | 0.27 秒 | 200 MiB |

- 両方とも `complete` は true、警告があるため終了値は 1。件数は警告と助言の合計です。時間とメモリは JSON 出力込みの 1 回の参考値です。レビュー前の件数から適合率は算出できません。
- 各リビジョンの `tb/sim.toml` 先頭の build と、対応する `docs/strategy/blocks.toml` の sources を使用しました。`--profile tb --timescale 1ns/1ps --top <トップ> --format json` に、Accellera UVM 2020.3.2 の src を `-I` と `--external-dir` の両方で指定。build の include を順に追加し、`uvm_pkg.sv`、RTL の sources、build の files の順で渡します。追加 define なし、ファイルごとに別のコンパイル単位です。
- DDR は既定時間単位を指定しないと `MissingTimeScale` 39 件で未完了でした。両プロジェクトの実行設定に合わせて上記の値を指定しました。個々のモジュール内の時間単位宣言を優先します。
- パラメータ化したクラスの `dynamic-cast-const` は型の組によって同じ位置で成功と失敗の両方が報告されます。位置と結果ごとにまとめ、元のメッセージは `originalDiagnostics` に保持します。集約後の総数は 4 回続けて一致しました。slang が返す特殊化ごとの内訳は変動するため、型の組が変わったときは再レビューします。
- テンプレートの乱数生成結果を確認関数に渡す箇所で破棄の誤報はありませんでした。プロジェクト内の独自の助言は `KL-TB-003` が順に 1 件と 7 件。余白を許容するかは未判定です。
