#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Recheck pinned upstream SV examples offline. Never execute code from the checkouts."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
W2 = '048abfd43ec572791c135497813d77bb7af35802'
NATIVE = '179ed5d0b443d22682fdeb1bf351408bf21f216a'
FORK = '5869a35d344e6f073806e178faa0c42323472db1'
REGRESS = '837de5d7484428d59c7f60409ca7bbbbd56b0d8c'
AMS = '21c351a15f5821734bab2e35362e0c6b9c181777'

# Only port directions, widths and names are relevant to the W2 check.
# This declaration contains no CPU logic and cannot be used for simulation.
PORTS = """`timescale 1ns/1ps
module ibex_core #(parameter RV32M=0, PMPEnable=0, ICache=0, BranchPredictor=0,
                             DbgTriggerEn=0)(
  input wire clk_i, rst_ni, test_en_i,
  input wire [31:0] hart_id_i, boot_addr_i,
  output wire instr_req_o,
  input wire instr_gnt_i, instr_rvalid_i,
  output wire [31:0] instr_addr_o,
  input wire [31:0] instr_rdata_i,
  input wire instr_err_i,
  output wire data_req_o,
  input wire data_gnt_i, data_rvalid_i,
  output wire data_we_o,
  output wire [3:0] data_be_o,
  output wire [31:0] data_addr_o, data_wdata_o,
  input wire [31:0] data_rdata_i,
  input wire data_err_i, irq_software_i, irq_timer_i, irq_external_i,
  input wire [14:0] irq_fast_i,
  input wire irq_nm_i, debug_req_i, fetch_enable_i,
  output wire alert_minor_o, alert_major_o, core_sleep_o);
endmodule
"""


def examples(repos):
    def read(repo, revision, path):
        return subprocess.check_output(['git', '-C', repos / ('kirimasim-' + repo),
                                        'show', f'{revision}:{path}'], encoding='utf-8')

    for name, rev, count in [('before', W2 + '^', 2), ('after', W2, 0)]:
        yield 'w2_' + name, 'KL-RTL-052', read('bench', rev, 'workloads/w2/tb.sv'), count

    source = read('formal-native', NATIVE, 'examples/contracts.sv')
    yield 'forwarded', 'KL-SVA-015', source, 1
    yield 'gated', 'KL-SVA-015', source.replace('= request;', '= request && full;'), 0

    text = read('formal-native', NATIVE, 'tests/sampled.py')
    module = re.search(r'module m\(input logic clk, input logic \[0:1\] x\);.*?endmodule', text, re.S)
    yield 'vector', 'KL-SVA-014', module[0], 2
    text = read('formal-native', NATIVE, 'tests/bit_cycles.py')
    for name, bits, count in [('feedback', '2:0', 1), ('separate_bits', '3:1', 0)]:
        line = next(s for s in text.split('"') if s == "assign y = {3'd0, y[" + bits + "] == 3'd0};")
        yield name, 'KL-RTL-051', f'module m(output wire [3:0] y); {line} endmodule', count

    text = read('formal', FORK, 'kirima/boundaries.py')
    counter = re.search(r'module counter\(input logic clk\);.*?endmodule', text, re.S)[0]
    yield 'same_bound', 'KL-SVA-016', counter.format(assume='cnt < 3', assertion='cnt < 3'), 1
    yield 'different_bound', 'KL-SVA-016', counter.format(assume='cnt < 3', assertion='cnt < 2'), 0

    text = read('regress', REGRESS, 'docs/PLAN.ja.md')
    block = re.search(r'string regfile;\s*int\s+mode;.*?\$readmemh\(regfile, reg_init\);\s*end',
                      text, re.S)[0]
    source = 'module m; logic [7:0] reg_init[0:31];\n' + block + '\nendmodule'
    yield 'checked_file', 'KL-TB-019', source, 0
    source = re.sub(r'  if \(!(\$value\$plusargs\("REGFILE=.*?\))\).*?;\n.*?;\n',
                    r"  void'(\1);\n", source)
    yield 'missing_check', 'KL-TB-019', source, 1

    source = read('ams', AMS, 'tests/ambiguous.sv')
    yield 'ambiguous', 'KL-AMS-001', source, 1
    yield 'renamed', 'KL-AMS-001', source.replace('sENSe', 'auxSense'), 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repos', type=Path, default=ROOT.parent,
                        help='parent directory of the five upstream git checkouts')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    results = {}
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / 'ports.sv').write_text(PORTS, encoding='utf-8')
        for name, rule, source, count in examples(args.repos):
            path = work / (name + '.sv')
            path.write_text(source, encoding='utf-8')
            profile = 'rtl' if rule.startswith('KL-RTL-') else 'tb'
            cmd = [binary, '--profile', profile, '--check', rule, '--format', 'json', path.name]
            if name.startswith('w2_'):
                cmd.extend(['ports.sv', '--top', 'top'])
            run = subprocess.run(cmd, cwd=work, capture_output=True, text=True, timeout=60)
            if run.returncode not in (0, 1):
                raise RuntimeError(f'{name}: {run.stderr} {run.stdout[:500]}')
            report = json.loads(run.stdout)
            sites = [f['location'] for f in report['findings'] if f['ruleId'] == rule]
            if not report['complete'] or len(sites) != count:
                raise ValueError(f'{name}: expected {count} {rule} findings, got {sites}')
            results[name] = {'rule': rule, 'sites': sites}
    print(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
