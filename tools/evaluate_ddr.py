#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Lint one DDR source mutation at a time in a disposable mixed-profile build."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from difflib import SequenceMatcher
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import tomllib

from evaluate_projects import prepare, uvm_digest

ROOT = Path(__file__).resolve().parents[1]
REVISION = '7ebb1c962f49276fe19670221043f298e0581467'
RULES = [rule for profile in ('rtl', 'tb')
         for rule in tomllib.loads((ROOT / 'examples' / f'{profile}-ddr.toml').read_text())['optionalChecks']]


def patches(repo, revision):
    paths = subprocess.check_output(['git', '-C', repo, 'ls-tree', '-r', '--name-only',
                                     revision, '--', 'mutants'], text=True)
    for path in sorted(paths.splitlines()):
        if not path.endswith('.patch'):
            continue
        patch = subprocess.check_output(['git', '-C', repo, 'show', f'{revision}:{path}'])
        old = re.findall(rb'^--- a/(.+)$', patch, re.M)
        new = re.findall(rb'^\+\+\+ b/(.+)$', patch, re.M)
        if len(old) != 1 or old != new:
            raise ValueError(f'Expected a single in-place change: {path}')
        target = Path(old[0].decode())
        if target.is_absolute() or '..' in target.parts:
            raise ValueError(f'Invalid patch target: {path}')
        yield Path(path).stem, target, patch


def lint(binary, work, enabled, rules=RULES, defines=()):
    flags = [arg for rule in rules for arg in ('--check', rule)] if enabled else []
    flags.extend(arg for name in defines for arg in ('-D', name))
    run = subprocess.run([binary, '--config', 'lint.toml', '--format', 'json', *flags],
                         cwd=work, capture_output=True, timeout=180)
    if run.returncode not in (0, 1):
        raise RuntimeError(f'Lint failed ({run.returncode}): {run.stderr[:400]}')
    report = json.loads(run.stdout)
    if not report['complete'] or report['exitCode'] != run.returncode:
        raise ValueError('Incomplete lint analysis')
    return report


def selected(report, rules=RULES):
    return [dict(rule=f['ruleId'], path=f['location']['path'], line=f['location']['line'],
                 column=f['location']['column']) for f in report['findings'] if f['ruleId'] in rules]


def on_changes(sites, target, original, changed):
    # Git can apply a hunk at an offset. Compare actual lines after application.
    matcher = SequenceMatcher(None, original.splitlines(), changed.splitlines(), autojunk=False)
    additions = {line for tag, _, _, start, end in matcher.get_opcodes()
                 if tag in ('insert', 'replace') for line in range(start + 1, end + 1)}
    for site in sites:
        site['onChangedLine'] = site['path'] == str(target) and site['line'] in additions


def batch(binary, source, work, jobs, rules=RULES, baseline=()):
    shutil.copytree(source, work)
    results = {}
    for name, target, patch in jobs:
        path = work / target
        original = path.read_bytes()
        try:
            subprocess.run(['git', 'apply', '-'], cwd=work, input=patch, check=True, timeout=30)
            changed = path.read_bytes()
            if original == changed:
                raise ValueError(f'{name}: patch did not change {target}')
            report = lint(binary, work, True, rules)
            if not any(i['path'] == str(target) for i in report['inputs']):
                raise ValueError(f'{name}: mutated file missing from build: {target}')
            results[name] = selected(report, rules)
            # The template has a known default bin in its unmodified testbench.
            # Require every baseline site to remain present in these RTL trials.
            for site in baseline:
                results[name].remove(site)
            if results[name]:
                on_changes(results[name], target, original, changed)
            print(name, [s['rule'] for s in results[name]], file=sys.stderr, flush=True)
        finally:
            path.write_bytes(original)
    return results


def comparable(report):
    # Slang can attach different specializations to a single external UVM
    # callback cast on repeated runs. Keep the finding, location and fingerprint.
    for f in report['findings']:
        if f['scope'] == 'external' and f['ruleId'] == 'slang/dynamic-cast-const':
            yield {k: v for k, v in f.items() if k != 'originalDiagnostics'}
        else:
            yield f


def evaluate(args, root):
    source = root / 'original'
    source.mkdir()
    prepare(args.ddr, args.ref, args.uvm, source, [])
    before = lint(args.binary, source, False)
    if args.previous:
        old = lint(args.previous, source, False)
        if old['exitCode'] != before['exitCode'] or list(comparable(old)) != list(comparable(before)):
            raise ValueError('Default exit code or findings changed')
    after = lint(args.binary, source, True)
    if selected(after):
        raise ValueError(f'Unexpected baseline advice: {selected(after)[:5]}')
    jobs, skipped = [], []
    for name, target, patch in patches(args.ddr, args.ref):
        if target.suffix not in ('.sv', '.svh'):
            skipped.append(name)
        elif not args.only or name in args.only:
            jobs.append((name, target, patch))
    if not jobs or (args.only and set(args.only) != {name for name, _, _ in jobs}):
        raise ValueError('Missing or unknown SV cases')

    results = {}
    workers = min(args.jobs, len(jobs))
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = [pool.submit(batch, args.binary, source, root / f'worker-{i}', jobs[i::workers])
                   for i in range(workers)]
        for future in futures:
            results.update(future.result())
    sites = [item for group in results.values() for item in group]
    return dict(revision=args.ref, uvmDigest=uvm_digest(before['inputs']),
                totalSites=len(sites), sitesOnChangedLines=sum(s['onChangedLine'] for s in sites),
                previousCompared=bool(args.previous), baseline=after['counts'],
                analyzed=len(results), skippedNonSV=skipped,
                mutationsWithAdvice=sum(bool(sites) for sites in results.values()),
                mutationsByRule=Counter(r for sites in results.values()
                                        for r in {site['rule'] for site in sites}),
                sites={key: sites for key, sites in results.items() if sites})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ddr', type=Path, required=True, help='Trusted DDR Git checkout')
    parser.add_argument('--ref', default=REVISION)
    parser.add_argument('--uvm', type=Path, required=True, help='UVM src directory')
    parser.add_argument('--binary', type=Path, default=Path('build/kirima-lint'))
    parser.add_argument('--previous', type=Path)
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--only', action='append', help='Select one patch stem (repeatable)')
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
