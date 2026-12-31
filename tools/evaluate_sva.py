#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Replay lint on a trusted kirimasim-formal-tests checkout and its Python reference models."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

CONFIG = Path(__file__).resolve().parents[1] / 'examples/sva-formal.toml'
CHECKS = {f'KL-SVA-{n:03}' for n in range(5, 13)}
LABEL = re.compile(r'^\s*(\w+)\s*:\s*(?:assert|cover|assume)\s+property\b')


def lint(binary, cwd, flags, *options):
    defines = [arg for flag in flags for arg in ('-D', flag)]
    run = subprocess.run([binary, '--format', 'json', *options, *defines, 'design.sv'],
                         cwd=cwd, capture_output=True, encoding='utf-8', timeout=30)
    if run.returncode not in (0, 1):
        raise RuntimeError(f'lint exited {run.returncode}: {run.stderr[:500]}')
    report = json.loads(run.stdout)
    if not report['complete']:
        raise RuntimeError('Incomplete lint analysis')
    return run.returncode, report['findings']


def inspect(args, cwd, name, text, flags=()):
    (cwd / 'design.sv').write_text(text, encoding='utf-8')
    if args.previous:
        options = ('--profile', 'tb')
        if lint(args.previous, cwd, flags, *options) != lint(args.binary, cwd, flags, *options):
            raise ValueError(f'{name}: default exit or findings changed')
    _, findings = lint(args.binary, cwd, flags, '--config', CONFIG, '--check', 'KL-SVA-012')
    # A label can precede its expression by several lines in the RTL fixtures.
    labels = {}
    label = None
    for number, line in enumerate(text.splitlines(), 1):
        match = LABEL.match(line)
        if match:
            label = match[1]
        labels[number] = label
    hits = set()
    for finding in findings:
        rule = finding['ruleId']
        if rule in CHECKS:
            label = labels[finding['location']['line']]
            if not label or (rule, label) in hits:
                raise ValueError(f'{name}: missing or duplicate label for {rule} at {label}')
            hits.add((rule, label))
    return hits


def evaluate(args, cwd):
    # The suite owns the waveforms, the fork model and the case matrices.
    # Import these only in the optional offline evaluation, never from the CLI.
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(args.suite))
    import disable_check
    import oracle
    import properties
    import vacuity

    catalog = properties.catalog()
    controls = {}
    sites, lost = Counter(), Counter()
    changed, differences = 0, 0
    for name, (_, flags) in sorted(catalog.items()):
        hits = inspect(args, cwd, name, properties.source(flags))
        sites.update(rule for rule, _ in hits)
        pair = name.rsplit('_', 1)[0]
        if controls.setdefault(pair, hits) != hits:
            raise ValueError(f'{name}: findings depend on waveform data')
        events = list(disable_check.differences(flags))
        differences += len(events)
        changed += bool(events)
        for event in events:
            if event['reason'] == 'disable':
                if ('KL-SVA-012', event['label']) not in hits:
                    raise ValueError(f'{name}: missed lost event {event}')
                lost[event['kind']] += 1

    locked, missed = Counter(), {}
    for name, (top, flags) in vacuity.CASES.items():
        source = (args.suite / 'rtl' / f'{top}.sv').read_text(encoding='utf-8')
        hits = inspect(args, cwd, name, source, flags)
        if 'HOLD_RESET' not in flags:
            if hits:
                raise ValueError(f'{name}: unexpected findings {hits}')
            continue
        premises = {('KL-SVA-005', label) for label in vacuity.vacuous_labels(top, flags)}
        covers = {('KL-SVA-006', label) for label in oracle.COVERS[top]}
        if not premises <= hits <= (premises | covers):
            raise ValueError(f'{name}: unexpected antecedent or cover labels {hits}')
        locked.update(rule for rule, _ in hits)
        missed[name] = sorted(label for _, label in covers - hits)

    irq = {}
    for name, (top, flags) in oracle.CASES.items():
        if top == 'irq':
            text = (args.suite / 'rtl/irq.sv').read_text(encoding='utf-8')
            irq[name] = sorted(inspect(args, cwd, name, text, flags))
    total = len(catalog) + len(vacuity.CASES) + len(irq)
    return dict(inputs=total, defaultComparisons=total if args.previous else 0,
                properties=dict(designs=len(catalog), pairs=len(controls), sites=sites,
                                changedDesigns=changed, differences=differences,
                                lostEventsWithAdvice=lost),
                vacuity=dict(designs=len(vacuity.CASES), lockedSites=locked,
                             unflaggedLockedCovers=missed), irq=irq)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path, help='Trusted checkout (imports its Python code)')
    parser.add_argument('--binary', type=Path, default=Path('build/kirima-lint'))
    parser.add_argument('--previous', type=Path, help='Optional baseline binary for default checks')
    args = parser.parse_args()
    args.suite = args.suite.resolve(strict=True)
    args.binary = args.binary.resolve(strict=True)
    if args.previous:
        args.previous = args.previous.resolve(strict=True)
    with TemporaryDirectory() as tmp:
        print(json.dumps(evaluate(args, Path(tmp)), indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
