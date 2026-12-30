# Trials on pinned projects

[日本語](EVALUATION.ja.md) · [Development plan](PLAN.md) · [Rule notes](rules/README.md)

Measured on 2026-12-30 on macOS arm64 with a Release build and slang `9ab65473`. The trials checked analysis completion and counts. They did not run simulations or DPI, or adjudicate every finding.

| Input | Top | Project | External UVM | Wall time | Peak RSS |
|---|---|---:|---:|---:|---:|
| [UVM template](https://github.com/kurochan001/kirimasim-uvm-template/tree/acbef59ddd4769abb7bdedf8687a0715ff66a409) | `tb_top` | 1,438 | 1,153 | 0.30 s | 211 MiB |
| [DDR](https://github.com/kurochan001/kirimasim-uvm-ddr/tree/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810) | `tb_ddr_mc` | 1,105 | 1,153 | 0.27 s | 200 MiB |

- Both analyses completed and returned 1 because of warnings. Counts include warnings and advice. The resource figures are single observations including JSON output. Unreviewed counts cannot establish precision.
- Use the first build in each revision's `tb/sim.toml` and the matching sources from `docs/strategy/blocks.toml`. Run `--profile tb --timescale 1ns/1ps --top <top> --format json` with the Accellera UVM 2020.3.2 src directory as both `-I` and `--external-dir`. Add the build's include paths in order and supply `uvm_pkg.sv`, RTL sources and the build's files in that order. Use no additional defines and separate compilation units.
- Without the default time scale DDR stopped with 39 `MissingTimeScale` errors. Both projects use the default above in their simulation setup. Local declarations take precedence.
- Specializations of a generic class can trigger both outcomes of `dynamic-cast-const` at a single site. Group by site and outcome and retain the messages in `originalDiagnostics`. Totals after grouping agreed across four successive runs. The set of type pairs reported by slang can vary, so changes in that set require review.
- Passing the randomization result to the template's checking function did not trigger a discard warning. Project-specific kirima-lint advice consisted of 1 and 7 `KL-TB-003` findings respectively. The intended padding remains unreviewed.

## DDR comparison constants

Run the same 14 design files alone with `--profile rtl --top ddr_mc --timescale 1ns/1ps --check KL-RTL-011`. Advice covered all 15 comparison sites in `mc_limits` identified in the [D6 record](https://github.com/kurochan001/kirimasim-uvm-ddr/blob/d4a2cf4e541dc48ffe226ba925ffadbd3d3b1810/docs/notes/d6.ja.md#L22). There were no other findings for this rule. Changing only these 15 constants from 7 to 8 bits in a temporary copy eliminated this advice. Both runs returned 1 with 128 other findings awaiting review.
