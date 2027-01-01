#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Statically check pinned SoC cases. No CPU checkout, firmware or simulation required."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
SOC = '6156193a676473f1da41e8eac26a6f68a2cfa229'
BEFORE = '225eea1c1558e71084f52b1acd7aa01dc530ca54'
AFTER = '49704d4a52aa0a4586cee9a3ab94d76f23c6b903'
RTL = ('KL-RTL-055', 'KL-RTL-056', 'KL-RTL-057')
TB = ('KL-TB-029', 'KL-TB-030', 'KL-SVA-018')


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'expected exactly one {old!r}')
    return text.replace(old, new)


def cases(repo):
    def read(path, revision=SOC):
        return subprocess.check_output(['git', '-C', repo, 'show', f'{revision}:{path}'],
                                       encoding='utf-8')

    def lines(path, first, last, revision=SOC):
        return ''.join(read(path, revision).splitlines(keepends=True)[first-1:last])

    # The two original port connections are sufficient. This shell has no CPU logic.
    header = """typedef struct packed {
  logic compressed_ready, issue_ready, register_ready, accept;
} response_t;
module core(output logic cvxif_req_o, input response_t cvxif_resp_i);
endmodule
module demo;
  core dut("""
    for tag, rev, hits in [('before', BEFORE, 1), ('after', AFTER, 0)]:
        text = read('sim/cva6/core.svh', rev)
        ports = text[text.index('.cvxif_req_o('):text.index('.noc_req_o(')].rstrip().removesuffix(',')
        yield 'cvxif_' + tag, TB, {'demo.sv': header + ports + ');\nendmodule\n'}, [], [TB[0]] * hits

    repro = {'vector_repro.sv': read('sim/cva6/vector_repro.sv')}
    yield 'vector', RTL, repro, [], [RTL[1]]
    yield 'vector_mux', RTL, repro, ['-D', 'VECTOR_MUX'], []

    bus = read('rtl/ibex/soc_bus.sv')
    uart = read('rtl/ibex/uart.sv')
    for tag, op in [('original', '>='), ('late', '>'), ('pulse', '==')]:
        source = replace_once(bus, 'mtime >= mtimecmp', f'mtime {op} mtimecmp')
        yield 'timer_' + tag, RTL, {'uart.sv': uart, 'soc_bus.sv': source}, ['--top', 'soc_bus'], (
            [] if tag == 'original' else [RTL[0]])

    # Reuse the actual interrupt equations and their unsigned signal widths.
    gated = """module demo(input logic [63:0] mtime, mtimecmp);
  localparam bit HasTimer = 1;
""" + lines('sim/cva6/config.svh', 50, 50) + 'endmodule\n'
    yield 'cva6_timer', RTL, {'demo.sv': gated}, [], []
    late = replace_once(gated, 'mtime >= mtimecmp', 'mtime > mtimecmp')
    yield 'cva6_late', RTL, {'demo.sv': late}, [], [RTL[0]]

    plic = """module demo(input logic pending, enabled,
  input logic [2:0] source_priority, threshold_value, output wire supervisor_irq);
""" + lines('sim/cva6/io_devices.svh', 52, 52) + 'endmodule\n'
    linux = """module demo(input logic pending, input logic [31:0] m_enable, s_enable,
  input logic [2:0] uart_priority, m_threshold, s_threshold, output wire machine_irq, supervisor_irq);
""" + lines('sim/cva6/linux_devices.svh', 35, 36) + 'endmodule\n'
    for name, source, term in [('plic', plic, 'threshold_value'), ('linux', linux, 's_threshold')]:
        yield name, RTL, {'demo.sv': source}, [], []
        mutant = replace_once(source, '> ' + term, '>= ' + term)
        yield name + '_equal', RTL, {'demo.sv': mutant}, [], [RTL[2]]

    both = replace_once(linux, '> m_threshold', '>= m_threshold')
    both = replace_once(both, '> s_threshold', '>= s_threshold')
    yield 'linux_both', RTL, {'demo.sv': both}, [], [RTL[2], RTL[2]]

    # Keep the original monitor and action blocks. Define SOC_VERIFY for the
    # control. Omitting the delay while retaining the assertions is a mutation.
    monitor = """module demo(input logic clk, rst_n, i_req, i_gnt, i_valid, d_req, d_gnt, d_valid,
  prev_i, prev_d, stopped, prev_exit, i_err, d_err, input int cycles);
""" + lines('sim/ibex/soc_tb.sv', 60, 72) + 'end end\n'
    checks = 'sim/ibex/verification.svh'
    for tag, omit, wait, expected in [('original', None, True, []),
                                      ('no_idle', 146, True, [TB[2]]),
                                      ('no_response', 144, True, [TB[2]]),
                                      ('early_finish', None, False, [TB[1]])]:
        props = ''.join(lines(checks, n, n+1) for n in (140, 142, 144, 146) if n != omit)
        args = ['-D', 'SOC_VERIFY'] if wait else []
        yield 'monitor_' + tag, TB, {'demo.sv': monitor + props + 'endmodule\n'}, args, expected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repo', type=Path, default=ROOT.parent / 'kirimasim-riscv-soc')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    results = {}
    for name, rules, files, options, expected in cases(args.repo):
        checks = [arg for rule in rules for arg in ('--check', rule)]
        with TemporaryDirectory() as tmp:
            for path, source in files.items():
                (Path(tmp) / path).write_text(source, encoding='utf-8')
            profile = 'rtl' if rules == RTL else 'tb'
            cmd = [binary, '--profile', profile, *checks, '--format', 'json', '--timescale',
                   '1ns/1ps', *options, *files]
            run = subprocess.run(cmd, cwd=tmp, text=True, capture_output=True, timeout=60)
        if run.returncode not in (0, 1):
            raise RuntimeError(f'{name}: {run.stderr} {run.stdout[:600]}')
        report = json.loads(run.stdout)
        found = [f for f in report['findings'] if f['ruleId'] in rules]
        if not report['complete'] or [f['ruleId'] for f in found] != expected:
            raise ValueError(f'{name}: expected {expected}, got {found}')
        results[name] = [{'id': f['ruleId'], 'location': f['location'],
                          'evidence': f['evidence']} for f in found]
    print(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
