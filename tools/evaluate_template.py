#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Review the cmd_dma builds, individual RTL mutations and G1 DPI-C probes offline."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import tomllib

from evaluate_ddr import ROOT, batch, comparable, lint, patches, selected
from evaluate_projects import prepare, uvm_digest

REVISION = '55ec4bfe2ed9bcbec9ee26702ca7c55c459ee820'
NEW = [rule for example in ('rtl-template', 'tb-template', 'tb-template-074')
       for rule in tomllib.loads((ROOT / 'examples' / f'{example}.toml').read_text())['optionalChecks']]
RELATED = ['KL-RTL-041', 'KL-RTL-042']
CHECKS = NEW + RELATED


def probe(args, work):
    result = {}
    for name in ('gap_slice', 'gap_dynamic', 'gap_queue'):
        path = f'docs/notes/m0-probes/dpi_arrays/{name}.sv'
        source = subprocess.check_output(['git', '-C', args.template, 'show', f'{REVISION}:{path}'])
        file = work / f'{name}.sv'
        file.write_bytes(source)
        run = subprocess.run([args.binary, '--profile', 'tb', '--check', 'KL-TB-018',
                              '--format', 'json', file.name], cwd=work, capture_output=True,
                             check=True, timeout=30)
        report = json.loads(run.stdout)
        if not report['complete']:
            raise ValueError(f'Incomplete analysis of {name}')
        result[name] = selected(report, NEW)
    return result


def build_info(args, work, build):
    defines = build.get('defines', ())
    default = lint(args.binary, work, False, defines=defines)
    if args.previous:
        old = lint(args.previous, work, False, defines=defines)
        if old['exitCode'] != default['exitCode'] or list(comparable(old)) != list(comparable(default)):
            raise ValueError(f"Default diagnostics changed for {build['name']}")
    trial = lint(args.binary, work, True, CHECKS, defines)
    return dict(counts=default['counts'], exitCode=default['exitCode'],
                inputs=Counter(i['role'] for i in trial['inputs']),
                uvmDigest=uvm_digest(trial['inputs']), baseline=selected(trial, CHECKS))


def evaluate(args, root):
    source = root / 'original'
    source.mkdir()
    prepare(args.template, REVISION, args.uvm, source, [])
    configs = tomllib.loads((source / 'tb/sim.toml').read_text())['build']
    main = configs[0]['name']
    builds = [b for b in configs if b['name'] == main or b.get('base') == main]
    cases = list(patches(args.template, REVISION))
    if any(target.parts[0] != 'rtl' or target.suffix not in ('.v', '.sv', '.svh')
           for _, target, _ in cases):
        raise ValueError('Expected RTL-only mutations')
    results = {}
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        info = dict(zip((b['name'] for b in builds),
                        pool.map(lambda b: build_info(args, source, b), builds)))
        workers = min(args.jobs, len(cases))
        futures = [pool.submit(batch, args.binary, source, root / f'worker-{i}', cases[i::workers],
                               CHECKS, info[main]['baseline']) for i in range(workers)]
        for future in futures:
            results.update(future.result())
    sites = [site for group in results.values() for site in group]
    return dict(revision=REVISION, previousCompared=bool(args.previous),
                builds=info, dpiProbes=probe(args, root), mutationBuild=main,
                analyzed=len(results), mutationsWithAdvice=sum(bool(group) for group in results.values()),
                mutationsWithNewIds=sum(any(s['rule'] in NEW for s in group) for group in results.values()),
                sitesByRule=Counter(s['rule'] for s in sites),
                sitesOnChangedLines=sum(s['onChangedLine'] for s in sites),
                sites={name: group for name, group in results.items() if group})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--template', type=Path, required=True, help='Trusted template Git checkout')
    parser.add_argument('--uvm', type=Path, required=True, help='UVM src directory')
    parser.add_argument('--binary', type=Path, default=Path('build/kirima-lint'))
    parser.add_argument('--previous', type=Path)
    parser.add_argument('--jobs', type=int, default=1)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    args.binary = args.binary.resolve(strict=True)
    if args.previous:
        args.previous = args.previous.resolve(strict=True)
    with TemporaryDirectory() as tmp:
        print(json.dumps(evaluate(args, Path(tmp)), indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
