# kirima-lint が認めているオープンソースツールと用途

[English](OPEN_SOURCE_TOOLS.md) · [README](../README.ja.md) · [AI 開発方針](../AI_POLICY.ja.md)

規則ごとに検出例と、似ていても検出しない対照例を確認します。提案段階の診断は実装済みの規則と区別します。

表では最低要件（≥）、固定版、動作確認例を区別します。ツールは記載した用途に限って使います。

| ツール | 認められている用途 | 利用条件と制限 | 根拠 |
| --- | --- | --- | --- |
| slang | Verilog と SystemVerilog の入力を構文解析し、エラボレーションします。 | 固定した版を使い、フロントエンドの診断と kirima-lint の規則を区別します。 | [CMakeLists.txt](../CMakeLists.txt) · [README](../README.ja.md) |
| slang-tidy | 任意の検査を `--tidy` で選択します。 | ビルドで `KL_WITH_TIDY` を有効にします。kirima-lint 独自の規則数には含めません。 | [README](../README.ja.md) · [CMakeLists.txt](../CMakeLists.txt) |
| Git、CMake ≥ 3.28、GCC / Clang、Python ≥ 3.12、CTest | 依存先の取得、ビルド、回帰試験に使います。 | C++20 対応のコンパイラと指定のビルド設定を使います。ビルドの成功だけでは期待する診断を決められません。 | [README](../README.ja.md) · [ci.yml](../.github/workflows/ci.yml) |

## 一覧にない用途とソースコードの扱い

一覧にないツールや用途は、名前、版、目的、根拠にしたい情報を添えて事前に[保守者に確認](https://github.com/kurochan001/kirima-lint/issues/new/choose)してください。CI で使用した実績だけで、出力を期待値の根拠にはできません。

ツールの実行許可はソースの閲覧や移植の許可を含みません。実装担当には GPL・LGPL のソースを渡しません。[商用 EDA ツールの制限と承認手順](../AI_POLICY.ja.md)に従ってください。
