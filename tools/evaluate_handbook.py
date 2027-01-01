#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare pinned handbook sources before and after each fix. Only Git and kirima-lint run."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
CURRENT = '81480a8a83a6ce6660d64795eb1ca3ef5bddae85'
ORDER = ('ae89fddde26bfb9876a396769bedb36103f7cec6', '980d87cea08fcfe1c9522c309f130363b19db5f3')
MONITOR = ('bc0aee738217880d3465a2986a7623cf0464709b', '45f853d93a9cd7a8a6976bd0c51b14ac0d35842f')
READY = ('e466cc09d5fdc6fbb37efd2650f9aad4ba8e9af8', '0c037651409e49317409a4bbba2622878dbd89c5')
LIMIT = ('6c0c64bc5f9a7542c78d942ec6a414e0eebc0fdd', '3dfd03a9cd96391a17005cd4d36efecbdf35bc49')
WIDTH = ('b3cd10755dc561be50bd2604a386588ff877a6a2', '7cc489cf593dc71090f0cc595aa260e86130154d')


def cases(repo):
    def git(*args):
        return subprocess.check_output(['git', '-C', repo, *args], encoding='utf-8')

    def read(revision, *paths):
        return {Path(p).name: git('show', f'{revision}:examples/{p}') for p in paths}

    def tree(revision, path):
        names = git('ls-tree', '-r', '--name-only', revision, f'examples/{path}').split()
        # Packages come first, as the analysis needs them before their imports.
        names = sorted((n for n in names if '/rtl/' in n and n.endswith('.sv')),
                       key=lambda n: ('_pkg' not in n, 'mxfp4_pkg' not in n, n))
        return read(revision, *(n.removeprefix('examples/') for n in names))

    for tag, n in (('before', 0), ('after', 1)):
        def hits(*lines):
            return [] if n else list(lines)

        yield ('order_' + tag, 'KL-RTL-058',
               read(ORDER[n], 'local-axi4/rtl/axi4_ram.sv', 'local-axi-reorder/rtl/reorder.sv'),
               ['--top', 'reorder'], hits(23, 25))
        monitor = read(MONITOR[n], 'local-performance-monitor/rtl/perf_monitor.sv')
        yield 'slots2_' + tag, 'KL-RTL-059', monitor, ['-G', 'SLOTS=2'], hits(30)
        yield 'slots4_' + tag, 'KL-RTL-059', monitor, [], []
        yield 'apb_' + tag, 'KL-RTL-062', read(READY[n], 'gitlab-apb/rtl/apb_regs.sv'), [], hits(20)
        yield ('uart_' + tag, 'KL-RTL-062',
               read(READY[n], 'gitlab-uart/rtl/uart.sv', 'gitlab-apb-uart/rtl/apb_uart.sv'),
               ['--top', 'apb_uart'], hits(35))
        yield ('limit_' + tag, 'KL-TB-031',
               read(LIMIT[n], 'local-activation/rtl/pwl_activation.sv',
                    'local-activation/tb/activation_tb.sv'), [], hits(35))
        yield ('width_' + tag, 'KL-TB-032',
               {**tree(WIDTH[n], 'local-mxfp4'), **read(WIDTH[n], 'local-mxfp4/tb/tb_mp_gemm.sv')},
               ['--top', 'tb_mp_gemm'], hits(47))

    # The record of the scan example has no faulty revision. Remove the fault
    # inputs from the function again, as they were when Icarus exposed them.
    scan = read(CURRENT, 'local-scan-atpg/rtl/scan_logic.sv')
    yield 'scan', 'KL-RTL-060', scan, [], []
    source = scan['scan_logic.sv']
    hidden, calls = re.subn(r',fault_enable,fault_site,fault_value\)', ')', source)
    formal = ', input enabled, input [2:0] selected, input stuck'
    if calls != 7 or hidden.count(formal) != 1:
        raise ValueError('unexpected scan_logic.sv')
    hidden = hidden.replace(formal, '').replace(
        'inject=(enabled && int\'(selected)==site', 'inject=(fault_enable && int\'(fault_site)==site')
    hidden = hidden.replace('? stuck : value', '? fault_value : value')
    yield 'scan_hidden', 'KL-RTL-060', {'scan_logic.sv': hidden}, [], list(range(16, 23))

    probe = read(CURRENT, 'local-sva-patterns/probes/eval.sv')
    for define, lines in [('GOTO_FIRST_CYCLE', 1), ('RANGE_ANTECEDENT', 1), ('LOCALVAR_GOTO', 1),
                          ('UNBOUNDED_CONSEQUENT', 1), ('RANGE_CONSEQUENT', 0),
                          ('LOCALVAR_FIXED', 0)]:
        yield 'probe_' + define.lower(), 'KL-SVA-019', probe, ['-D', define], lines
    yield ('pattern_order', 'KL-SVA-019',
           read(CURRENT, 'local-sva-patterns/sva/pat_order.sv',
                'local-sva-patterns/sva/pat_report.svh'), ['--top', 'pat_order_sva'], [20])

    # Findings that remain in the current revision.
    yield ('image_dma', 'KL-RTL-062',
           read(CURRENT, 'local-image-soc/rtl/image_dma.sv', 'local-image-sobel/rtl/sobel_stream.sv',
                'local-conv-window/rtl/conv_window.sv'),
           ['--top', 'image_dma'], [31])
    yield ('topk', 'KL-RTL-060',
           read(CURRENT, 'local-topk/rtl/topk_select.sv', 'local-topk/topk_formal.sv'),
           ['--top', 'topk_formal'], [35])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repo', type=Path, default=ROOT.parent / 'lsi-verification-handbook')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    results = {}
    for name, rule, files, options, expected in cases(args.repo):
        with TemporaryDirectory() as tmp:
            for path, source in files.items():
                (Path(tmp) / path).write_text(source, encoding='utf-8')
            profile = 'rtl' if rule.startswith('KL-RTL-') else 'tb'
            sources = [path for path in files if not path.endswith('.svh')]
            cmd = [binary, '--profile', profile, '--check', rule, '--format', 'json', '--timescale',
                   '1ns/1ps', *options, *sources]
            run = subprocess.run(cmd, cwd=tmp, text=True, capture_output=True, timeout=60)
        if run.returncode not in (0, 1):
            raise RuntimeError(f'{name}: {run.stderr} {run.stdout[:600]}')
        report = json.loads(run.stdout)
        found = [f for f in report['findings'] if f['ruleId'] == rule]
        lines = sorted(f['location']['line'] for f in found)
        matched = len(lines) == expected if isinstance(expected, int) else lines == expected
        if not report['complete'] or not matched:
            raise ValueError(f'{name}: expected {rule} at {expected}, got {found}')
        results[name] = {'rule': rule, 'sites': [
            {'location': f['location'], 'evidence': f['evidence']} for f in found]}
    print(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
