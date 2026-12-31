#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Reproduce coverage advice on kirimasim-unr designs and their testbenches."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PROFILES = {
    'rtl': [f'KL-RTL-{i:03}' for i in range(33, 39)],
    'tb': [f'KL-COV-{i:03}' for i in range(4, 7)],
}


def projects(suite):
    # Compile alternatives separately: several fixtures define the same module.
    files = set()
    for folder in ('docs', 'tests/fixtures'):
        files.update(p.relative_to(suite) for p in (suite / folder).rglob('*.sv'))
    designs = sorted(p for p in files if not p.name.startswith('tb'))
    if not designs:
        raise ValueError('No kirimasim-unr designs found')
    used = set(designs)
    for design in designs:
        yield [design]
        if design.parent.name == 'u1':
            continue
        if design.parent.name == 'example-l1':
            benches = ['tb_command_unit.sv' if design.stem == 'command_unit'
                       else 'tb_guarded_unit.sv']
        elif design.parent.name == 'u2b':
            benches = (['tb_xgap_reset.sv'] if design.stem == 'xgap_reset'
                       else ['tb_xgap.sv', 'tb_xgap_time0.sv'])
        else:
            benches = ['tb.sv']
        for name in benches:
            bench = design.with_name(name)
            if bench not in files:
                raise FileNotFoundError(bench)
            used.add(bench)
            yield [design, bench]
    if files != used:
        raise ValueError(f'Unpaired files: {files - used}')


def lint(suite, binary, sources, *options):
    run = subprocess.run([binary, '--format', 'json', *options, *sources], cwd=suite,
                         capture_output=True, encoding='utf-8', timeout=60)
    if run.returncode not in (0, 1):
        raise RuntimeError(f'{sources}: exit {run.returncode} {run.stderr[:400]}')
    report = json.loads(run.stdout)
    if not report['complete']:
        raise ValueError(f'{sources}: incomplete lint report')
    return run.returncode, report['findings']


def content(findings):
    # Fingerprints include the selected checks. Compare them only when
    # comparing binaries with the same configuration.
    return [{k: v for k, v in f.items() if k != 'fingerprint'} for f in findings]


def evaluate(args):
    inputs = list(projects(args.suite))
    hits = set()
    totals = Counter()
    comparisons = 0
    for paths in inputs:
        for profile, rules in PROFILES.items():
            config = ROOT / 'examples' / f'{profile}-unr.toml'
            baseline = lint(args.suite, args.binary, paths, '--profile', profile)
            if args.previous:
                if lint(args.suite, args.previous, paths, '--profile', profile) != baseline:
                    raise ValueError(f'{paths} {profile}: default exit or findings changed')
                comparisons += 1
            status, findings = lint(args.suite, args.binary, paths, '--config', config)
            existing = [f for f in findings if f['ruleId'] not in rules]
            if status != baseline[0] or content(existing) != content(baseline[1]):
                raise ValueError(f'{paths} {profile}: advice changed other findings or exit')
            for finding in findings:
                rule = finding['ruleId']
                if rule in rules:
                    loc = finding['location']
                    if finding['severity'] != 'advice':
                        raise ValueError(f'{rule}: expected advice')
                    hits.add((rule, loc['path'], loc['line'], loc['column']))
                    totals[rule] += 1
    unique = Counter(site[0] for site in hits)
    return dict(files=len({p for paths in inputs for p in paths}), projects=len(inputs),
                configurations=len(inputs) * len(PROFILES), defaultComparisons=comparisons,
                findings=totals, uniqueSites=unique, sites=sorted(hits))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path, help='Local kirimasim-unr checkout')
    parser.add_argument('--binary', type=Path, default=Path('build/kirima-lint'))
    parser.add_argument('--previous', type=Path, help='Optional previous binary to compare defaults')
    args = parser.parse_args()
    args.suite = args.suite.resolve(strict=True)
    args.binary = args.binary.resolve(strict=True)
    if args.previous:
        args.previous = args.previous.resolve(strict=True)
    print(json.dumps(evaluate(args), indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
