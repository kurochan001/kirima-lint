#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Reproduce the mixed lint trials from trusted local archives. No network or simulation."""
import argparse
from collections import Counter
import io
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tarfile
import tempfile
import time
import tomllib

import rtl_review
from verify_report import IDENTITY, parse_report, sha256, verify


REVISIONS = {'template': 'acbef59ddd4769abb7bdedf8687a0715ff66a409',
             'ddr': 'd4a2cf4e541dc48ffe226ba925ffadbd3d3b1810'}
UVM_INPUTS = '719bd2ce0328fa43e340844cf7e0cb074f3ab9b47d45d65b8a7397f76d659dd1'
EXPERIMENTS = ['KL-RTL-012', 'KL-RTL-013', 'KL-RTL-014', 'KL-UVM-003']
RULES = ['KL-RTL-011', 'KL-UVM-001', 'KL-UVM-002', 'KL-SVA-001', 'KL-SVA-002', 'KL-COV-001']


def prepare(repo, revision, uvm, root, rules):
    archive = subprocess.check_output(
        ['git', '-C', repo, 'archive', '--format=tar', revision, '--',
         'rtl', 'tb', 'docs/strategy/blocks.toml'], timeout=60)
    with tarfile.open(fileobj=io.BytesIO(archive), mode='r:') as tar:
        if any(not (member.isfile() or member.isdir()) for member in tar):
            raise ValueError('unexpected entry in project archive')
        tar.extractall(root, filter='data')
    if any(entry.is_symlink() for entry in uvm.rglob('*')):
        raise ValueError('expected an unpacked UVM src directory without links')
    shutil.copytree(uvm, root / 'uvm')
    build = tomllib.loads((root / 'tb/sim.toml').read_text())['build'][0]
    blocks = tomllib.loads((root / 'docs/strategy/blocks.toml').read_text())['block']
    design, = [b for b in blocks if b['name'] == build['design']]
    config = dict(version=1, profile='mixed', top=build['top'], timescale='1ns/1ps',
                  rtlDirs=['rtl'], tbDirs=['tb'], externalDirs=['uvm'],
                  includeDirs=['uvm', *build['include']], optionalChecks=rules,
                  sources=['uvm/uvm_pkg.sv', *design['sources'], *build['files']])
    lines = [key + ' = ' + json.dumps(value, ensure_ascii=False) for key, value in config.items()]
    (root / 'lint.toml').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def uvm_digest(inputs):
    items = [dict(path=entry['path'].removeprefix('uvm/'), sha256=entry['sha256'])
             for entry in inputs if entry.get('role') == 'external']
    return sha256(json.dumps(sorted(items, key=lambda x: x['path']),
                             sort_keys=True, separators=(',', ':')).encode())


def measure(cli, root, extra=()):
    # The timing process reports the peak for this child alone, excluding Git,
    # Python validation and previous measurements.
    mac = sys.platform == 'darwin'
    flags = ['-l'] if mac else ['-f', '%M peak_kib']
    start = time.monotonic()
    run = subprocess.run(['/usr/bin/time', *flags, cli, '--config', 'lint.toml', '--format', 'json', *extra],
                         cwd=root, stdin=subprocess.DEVNULL, capture_output=True,
                         timeout=120, env={**os.environ, 'LC_ALL': 'C'})
    wall = time.monotonic() - start
    pattern = rb'(\d+)\s+maximum resident set size' if mac else rb'(\d+) peak_kib'
    match = re.search(pattern, run.stderr)
    if not match:
        raise ValueError('peak memory unavailable, check /usr/bin/time')
    peak = int(match[1]) * (1 if mac else 1024)
    report = parse_report(run.stdout)
    if not report['complete'] or run.returncode != report['exitCode']:
        raise ValueError('analysis incomplete or exit code mismatch')
    if uvm_digest(report['inputs']) != UVM_INPUTS:
        raise ValueError('unexpected UVM input bytes or file set')
    selected = {k: report[k] for k in (*IDENTITY, 'inputs', 'setupFiles')}
    verify(report, selected, root)
    return report, wall, peak


def signature(report):
    """Compare stable observables and count policy identity changes separately."""
    sites = rtl_review.finding_sites(report)
    fingerprints = Counter((f['ruleId'], json.dumps(f['location'], sort_keys=True),
                            f['evidence'].get('outcome'), f.get('fingerprint'))
                           for f in report['findings'])
    return sites, fingerprints


def check_ddr_control(cli, root, report):
    # Change only the 15 comparison literals in the disposable archive.
    path = root / 'rtl/mc_limits.sv'
    original = path.read_bytes()
    pattern = re.compile(rb"([<>=!]=?\s+)7'd4(?![0-9])")
    offsets = [m.start() + len(m[1]) for m in pattern.finditer(original)]
    expected = Counter((original[:pos].count(b'\n') + 1, pos - original.rfind(b'\n', 0, pos))
                       for pos in offsets)
    locations = [f['location'] for f in report['findings'] if f['ruleId'] == 'KL-RTL-011']
    observed = Counter((loc['line'], loc['column']) for loc in locations
                       if loc['path'] == 'rtl/mc_limits.sv')
    if len(offsets) != 15 or len(locations) != 15 or observed != expected:
        raise ValueError('DDR comparison sites differ from the reference set')
    if any(loc.get('endLine') != loc['line'] or loc.get('endColumn') != loc['column'] + 4
           for loc in locations):
        raise ValueError('expected the entire sized comparison literal')
    path.write_bytes(pattern.sub(rb"\g<1>8'd4", original))
    control, _, _ = measure(cli, root)
    if any(f['ruleId'] == 'KL-RTL-011' for f in control['findings']):
        raise ValueError('a width finding remains in the control')
    return {'detected': len(locations), 'controlFindings': 0}


def check_format_control(name, cli, root, report):
    """Check fixed operator/specifier pairs, including three in one UVM macro."""
    # Each tuple has the physical line and byte column of ? followed by those
    # of %s. The source in the pinned archive is the independent width oracle.
    sites = {'tb/agents/irq/irq_agent_pkg.sv': [(22, 98, 22, 62)]}
    if name == 'ddr':
        sites.update({
            'tb/env/ddr_mc_perf_monitor.svh': [(177, 140, 177, 81)],
            'tb/sw/ddr_mc_sw_pkg.sv': [(110, 60, 110, 33), (118, 61, 118, 34)],
            'tb/tests/ddr_mc_axi_tests.svh': [(504, 21, 503, 61), (504, 51, 503, 72),
                                              (504, 78, 503, 78)]})
    expected = Counter()
    originals = {}
    controls = {}
    pair = re.compile(rb'\?\s*("[^"\\]*")\s*:\s*("[^"\\]*")')
    for path, pairs in sites.items():
        originals[path] = (root / path).read_bytes()
        lines = originals[path].splitlines(keepends=True)
        # Change only the literal types. Work backwards to preserve offsets.
        for row, col, fmt_row, fmt_col in sorted(pairs, reverse=True):
            line = lines[row - 1]
            match = pair.match(line, col - 1)
            if not match or lines[fmt_row - 1][fmt_col - 1:fmt_col + 1] != b'%s':
                raise ValueError(f'unexpected conditional or specifier in {path}')
            a, b = (len(literal) - 2 for literal in match.groups())
            expected[(path, row, col, fmt_row, fmt_col, a, b, 8 * max(a, b))] += 1
            for group in (2, 1):
                start, end = match.span(group)
                line = line[:start] + b"string'(" + line[start:end] + b")" + line[end:]
            lines[row - 1] = line
        controls[path] = b''.join(lines)

    observed = Counter()
    for f in report['findings']:
        if f['ruleId'] != 'KL-TB-003':
            continue
        op = f['location']
        links = f['relatedLocations']
        if op.get('unmappedReason') == 'macro':
            op, spec = links
        else:
            spec, = links
        ev = f['evidence']
        if (f['severity'] != 'advice' or f['role'] != 'tb' or op['path'] != spec['path']
                or ev['format'] != '%s' or op['line'] != op['endLine']
                or spec['line'] != spec['endLine'] or spec['endColumn'] != spec['column'] + 2
                or op['endColumn'] != op['column'] + 1):
            raise ValueError('unexpected format finding or range')
        observed[(op['path'], op['line'], op['column'], spec['line'], spec['column'],
                  ev['leftBytes'], ev['rightBytes'], ev['packedWidth'])] += 1
    if expected != observed:
        raise ValueError('format sites or widths differ from the reference set')
    try:
        for path, content in controls.items():
            (root / path).write_bytes(content)
        control, _, _ = measure(cli, root)
    finally:
        for path, content in originals.items():
            (root / path).write_bytes(content)
    if any(f['ruleId'] == 'KL-TB-003' for f in control['findings']):
        raise ValueError('a format finding remains after explicit string casts')
    return dict(detected=observed.total(), controlFindings=0, controlGate=control['gate'])


def check_policy_control(cli, root, report):
    """Round-trip every unique candidate only in the disposable archive."""
    def key(item):
        return item['ruleId'], item.get('fingerprint')

    groups = Counter(key(f) for f in report['findings'] if f.get('fingerprint'))
    unique = {k for k, count in groups.items() if count == 1}
    ambiguous = set(groups) - unique
    path = root / 'trial-baseline.json'
    before = None
    for lang in ('en', 'ja'):
        run = subprocess.run([cli, '--config', 'lint.toml', '--format', 'baseline',
                              '--lang', lang], cwd=root, stdin=subprocess.DEVNULL,
                             capture_output=True, timeout=120)
        if run.returncode != report['exitCode']:
            raise ValueError('baseline export changed the lint outcome')
        doc = json.loads(run.stdout)
        if (doc['schema'] != 'kirima-lint.baseline/1' or len(doc['entries']) != len(unique)
                or {key(f) for f in doc['entries']} != unique):
            raise ValueError('candidate list differs from the unambiguous findings')
        if before is None:
            path.write_bytes(run.stdout)
            before = run.stdout
        elif run.stdout != before:
            raise ValueError('candidate export changed across languages')
        trial, _, _ = measure(cli, root, ('--lang', lang, '--baseline', path.name))
        if signature(trial) != signature(report) or trial['inputs'] != report['inputs']:
            raise ValueError('applying a baseline changed the finding set')
        for f in trial['findings']:
            expected = 'known-debt' if key(f) in unique else 'new'
            if f['status'] != expected:
                raise ValueError('baseline assigned the wrong status')
        notes = trial.get('policyNotes', [])
        if (len(notes) != len(ambiguous) or {key(n) for n in notes} != ambiguous
                or any(n['kind'] != 'ambiguous' for n in notes)):
            raise ValueError('unexpected baseline note')
    return dict(matched=len(unique), ambiguousGroups=len(ambiguous),
                newByScope=Counter(f['scope'] for f in trial['findings'] if f['status'] == 'new'),
                gate=trial['gate'])


def check_experiments(cli, root, report):
    """Bind experimental probes under the real top, then change just one site per probe."""
    top = report['configuration']['top']
    fixtures = Path(__file__).resolve().parents[1] / 'tests'
    cases = {
        'rtl/kl_transfer.sv': ('cases/transfer.sv', 'stage = d;', 'stage <= d;',
                               'KL-RTL-012', 'stage'),
        'rtl/kl_reset.sv': ('cases/reset.sv', "if (!rst_n) valid <= 1'b0;",
                            "if (!rst_n) begin valid <= 1'b0; q <= 1'b0; end",
                            'KL-RTL-013', 'q'),
        'rtl/kl_conditional.sv': ('cases/conditional.sv', 'if (en) y = d;',
                                  "if (en) y = d; else y = 1'b0;", 'KL-RTL-014', 'y'),
        'tb/kl_path.sv': ('projects/objection.sv', 'if (stop_now) return;',
                          'if (stop_now) begin phase.drop_objection(this); return; end',
                          'KL-UVM-003', 'return'),
    }
    original = Counter((f['ruleId'], f['location']['path']) for f in report['findings']
                       if f['ruleId'] in EXPERIMENTS)
    if any((root / name).exists() for name in cases):
        raise ValueError('probe name collision')
    for name, (src, _, _, _, _) in cases.items():
        shutil.copyfile(fixtures / src, root / name)
    with (root / 'tb/kl_path.sv').open('a', encoding='utf-8') as stream:
        stream.write(f'\nbind {top} kl_path_probe kl_injected();\n')

    def extra_sites():
        trial, _, _ = measure(cli, root, tuple(cases))
        actual = Counter()
        for f in trial['findings']:
            if f['ruleId'] not in EXPERIMENTS:
                continue
            loc = f['location']
            name = loc['path']
            if name in cases:
                line = (root / name).read_bytes().splitlines()[loc['line'] - 1]
                token = line[loc['column'] - 1:loc['endColumn'] - 1]
                if (loc['line'] != loc['endLine'] or token != cases[name][4].encode()
                        or f['severity'] != 'advice' or f['scope'] != 'project'):
                    raise ValueError(f'unexpected probe finding in {name}')
            actual[(f['ruleId'], name)] += 1
        actual.subtract(original)
        return +actual, -actual

    expected = Counter((values[3], name) for name, values in cases.items())
    if extra_sites() != (expected, Counter()):
        raise ValueError('experimental checks did not identify each injected site exactly once')
    for name, (_, before, after, _, _) in cases.items():
        path = root / name
        body = path.read_text(encoding='utf-8')
        if body.count(before) != 1:
            raise ValueError(f'unexpected probe source in {name}')
        path.write_text(body.replace(before, after), encoding='utf-8')
    if extra_sites() != (Counter(), Counter()):
        raise ValueError('experimental control findings changed')
    return {'detected': sorted(EXPERIMENTS), 'controlFindings': 0}


def evaluate(name, repo, uvm, cli, count, experimental, policy_control, format_control,
             review_rtl=False):
    revision = REVISIONS[name]
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        prepare(repo, revision, uvm, root, RULES + (EXPERIMENTS if experimental else []))
        report, wall, peak = measure(cli, root)
        sites, keys = signature(report)
        elapsed = [wall]
        changed_keys = []
        for _ in range(count - 1):
            another, wall, rss = measure(cli, root)
            new_sites, new_keys = signature(another)
            if (new_sites != sites or another['configSha256'] != report['configSha256']
                    or another['inputs'] != report['inputs'] or another['gate'] != report['gate']):
                raise ValueError('run changed with identical project inputs')
            changed_keys.append(sum((new_keys - keys).values()))
            elapsed.append(wall)
            peak = max(peak, rss)
        result = dict(revision=revision, tool=report['tool'], configSha256=report['configSha256'],
                      inputRoles=Counter(f['role'] for f in report['inputs']),
                      gate=report['gate'], counts=report['counts'], repeat=count,
                      rules=Counter(f['ruleId'] for f in report['findings']
                                    if f['ruleId'].startswith('KL-')),
                      changedFingerprints=changed_keys,
                      medianSeconds=round(statistics.median(elapsed), 3), maxRssBytes=peak)
        if review_rtl:
            result['rtlReview'] = rtl_review.review(cli, root, report, measure)
            result['rtlReview'].update(cliSha256=sha256(cli.read_bytes()), uvmInputs=UVM_INPUTS)
        if format_control:
            result['formatControl'] = check_format_control(name, cli, root, report)
        if policy_control:
            result['policyControl'] = check_policy_control(cli, root, report)
        if experimental:
            result['experimentalControl'] = check_experiments(cli, root, report)
        if name == 'ddr':
            result['widthControl'] = check_ddr_control(cli, root, report)
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', required=True, type=Path)
    parser.add_argument('--template', required=True, type=Path)
    parser.add_argument('--ddr', required=True, type=Path)
    parser.add_argument('--uvm-src', required=True, type=Path)
    parser.add_argument('--repeat', type=int, default=3)
    parser.add_argument('--rtl-review', action='store_true',
                        help='compare KL-RTL-015 through 030 and review separate labelled RTL cases')
    parser.add_argument('--format-control', action='store_true',
                        help='verify format links and explicit string casts in temporary copies')
    parser.add_argument('--policy-control', action='store_true',
                        help='check English and Japanese baseline matching in temporary copies')
    parser.add_argument('--experimental', action='store_true',
                        help='include the experimental path checks and verify paired project probes')
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error('--repeat must be positive')
    try:
        cli = args.cli.resolve(strict=True)
        result = {key: evaluate(key, getattr(args, key), args.uvm_src, cli, args.repeat,
                                args.experimental, args.policy_control, args.format_control,
                                args.rtl_review)
                  for key in REVISIONS}
    except (KeyError, ValueError, RuntimeError, ImportError, OSError, tarfile.TarError,
            subprocess.SubprocessError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2, sort_keys=True))
    if any(any(r['changedFingerprints']) for r in result.values()):
        print('Finding identities changed between identical runs.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
