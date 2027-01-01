# Approved open-source tools and uses for kirima-lint

[日本語](OPEN_SOURCE_TOOLS.ja.md) · [README](../README.md) · [AI policy](../AI_POLICY.md)

Check each rule with a case it should flag and a similar case it should accept. A proposed diagnostic needs its own specification before it can count as implemented.

The table distinguishes minimum requirements (≥), pinned versions and examples of tested configurations. Use each tool only for the purpose shown.

| Tool | Approved use | Conditions and limits | Evidence |
| --- | --- | --- | --- |
| slang | Parse and elaborate Verilog and SystemVerilog inputs. | Use the pinned revision. Report front-end diagnostics separately from kirima-lint rules. | [CMakeLists.txt](../CMakeLists.txt) · [README](../README.md) |
| slang-tidy | Run optional checks selected with `--tidy`. | Requires a build with `KL_WITH_TIDY` enabled. Keep its checks out of the kirima-lint rule count. | [README](../README.md) · [CMakeLists.txt](../CMakeLists.txt) |
| Git, CMake ≥ 3.28, GCC / Clang, Python ≥ 3.12, CTest | Fetch dependencies, build and run regression cases. | Use a C++20 compiler and the documented build options. A clean build alone cannot establish the expected diagnosis. | [README](../README.md) · [ci.yml](../.github/workflows/ci.yml) |

## Other uses and source access

For an unlisted tool or a different use, [ask the maintainers](https://github.com/kurochan001/kirima-lint/issues/new/choose) first. Include the name, version, purpose and proposed evidence. Prior use in CI does not qualify a result as an expected value.

Running a tool grants no permission to inspect or port its source. Keep GPL or LGPL source out of implementation sessions. Follow the [commercial EDA restrictions and approval process](../AI_POLICY.md).
