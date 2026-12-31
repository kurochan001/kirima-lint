#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare pinned source examples. Only Git and kirima-lint run, never the upstream scripts."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from evaluate_series import PORTS, ROOT

DB = 'f63a42f8ada315ab176bd36047e51a96472a99b1'
BENCH = 'b7fa802500d20eff0cac44a2159b1ba0537c25d2'
VSCODE = '3702485c3667a5ddff7551bec6cba7c36c3f84fa'
BEFORE = 'aabb243ffcc5ae33b3bd06cc387a39840b5c3056'
AFTER = 'bfa9e79f793166c1bccf81d2bd208592d728e8cc'
REGISTERS = '51825af1da9a60316ea4d1a7bcf5bb78c1f4d3e9'


def examples(repos, uvm_src):
    def read(repo, revision, path):
        return subprocess.check_output(['git', '-C', repos / repo, 'show', f'{revision}:{path}'],
                                       encoding='utf-8')

    for stem, lines in [('adder', [6]), ('adder_fixed', [])]:
        source = read('kirima-db', DB, f'samples/material/{stem}.sv')
        yield stem, 'KL-RTL-053', {stem + '.sv': source}, [], lines

    w2 = read('kirimasim-bench', BENCH, 'workloads/w2/tb.sv')
    timing = read('kirimasim-vscode', VSCODE, 'test/fixtures/timing.sv')
    for fixed in (False, True):
        suffix = '_control' if fixed else ''
        source = w2.replace('repeat (4) @(posedge clk);', 'repeat (4) @(negedge clk);') if fixed else w2
        yield ('reset' + suffix, 'KL-TB-023', {'tb.sv': source, 'ports.sv': PORTS},
               ['--top', 'top'], [] if fixed else [101])
        source = timing.replace('#1 clk = 1;', '#3 clk = 1;') if fixed else timing
        yield ('setup' + suffix, 'KL-TB-024', {'timing.sv': source}, [],
               [] if fixed else [16, 19])

    for version, rev in [('before', BEFORE), ('after', AFTER)]:
        def material(*paths):
            return {Path(p).name: read('lsi-verification-handbook', rev, 'examples/local-' + p)
                    for p in paths}

        width = material('width-converter/rtl/axi_width64to32.sv', 'width-converter/tb/width_tb.sv')
        yield ('width_' + version, 'KL-TB-021', width, [], [32] if rev == BEFORE else [])
        common = ['axi4/rtl/axi4_ram.sv', 'dma/rtl/apb_dma.sv']
        dma = material(*common, 'dma/tb/dma_tb.sv')
        desc = material(*common, 'descriptor-dma/rtl/descriptor_dma.sv',
                        'descriptor-dma/tb/descriptor_tb.sv')
        for period in (0, 2):
            args = ['-G', f'STALL_PERIOD={period}']
            tag = f'_{period}_{version}'
            yield ('dma' + tag, 'KL-TB-021', dma, args,
                   [26] if rev == BEFORE and period else [])
            yield ('descriptor' + tag, 'KL-TB-021', desc, args,
                   ([27, 31] if period else [31]) if rev == BEFORE else [])

    if uvm_src:
        src = uvm_src.resolve(strict=True)
        options = ['--external-dir', src, '-I', src, '-D', 'UVM_NO_DPI', src / 'uvm_pkg.sv']
        db = {name: read('kirima-db', DB, f'samples/material/{name}')
              for name in ('adder.sv', 'adder_tb.sv')}
        yield 'recorder', 'KL-TB-022', db, ['--top', 'tb', *options], [16]
        ral = {Path(path).name: read('lsi-verification-handbook', REGISTERS,
                                    f'examples/local-uvm-reg-sequences/{path}')
               for path in ('rtl/reg_bank.sv', 'tb/regbus_if.sv', 'tb/reg_seq_pkg.sv', 'tb/top.sv')}
        yield 'registers', 'KL-UVM-022', ral, ['--top', 'top', *options], [235, 236]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repos', type=Path, default=ROOT.parent,
                        help='parent of four upstream Git checkouts with the specified revisions')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    parser.add_argument('--uvm-src', type=Path,
                        help='also check the recorder and register cases with a local UVM source tree')
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    results = {}
    for case, rule, files, options, expected in examples(args.repos, args.uvm_src):
        with TemporaryDirectory() as tmp:
            for name, source in files.items():
                (Path(tmp) / name).write_text(source, encoding='utf-8')
            profile = 'rtl' if rule.startswith('KL-RTL-') else 'tb'
            cmd = [binary, '--profile', profile, '--check', rule, '--format', 'json',
                   '--timescale', '1ns/1ps', *options, *files]
            run = subprocess.run(cmd, capture_output=True, cwd=tmp, text=True, timeout=60)
            if run.returncode not in (0, 1):
                raise RuntimeError(f'{case}: {run.stderr} {run.stdout[:500]}')
            report = json.loads(run.stdout)
            sites = [f['location'] for f in report['findings'] if f['ruleId'] == rule]
            if not report['complete'] or sorted(s['line'] for s in sites) != expected:
                raise ValueError(f'{case}: expected {rule} at {expected}, got {sites}')
            results[case] = {'rule': rule, 'sites': sites}
    print(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
