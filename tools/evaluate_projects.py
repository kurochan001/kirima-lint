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

from verify_report import IDENTITY, parse_report, sha256, verify


REVISIONS = {'template': 'acbef59ddd4769abb7bdedf8687a0715ff66a409',
             'ddr': 'd4a2cf4e541dc48ffe226ba925ffadbd3d3b1810'}
UVM_INPUTS = '719bd2ce0328fa43e340844cf7e0cb074f3ab9b47d45d65b8a7397f76d659dd1'
RULES = ['KL-RTL-011', 'KL-UVM-001', 'KL-UVM-002', 'KL-SVA-001', 'KL-SVA-002', 'KL-COV-001']


def prepare(repo, revision, uvm, root):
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
                  includeDirs=['uvm', *build['include']], optionalChecks=RULES,
                  sources=['uvm/uvm_pkg.sv', *design['sources'], *build['files']])
    lines = [key + ' = ' + json.dumps(value, ensure_ascii=False) for key, value in config.items()]
    (root / 'lint.toml').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def uvm_digest(inputs):
    items = [dict(path=entry['path'].removeprefix('uvm/'), sha256=entry['sha256'])
             for entry in inputs if entry.get('role') == 'external']
    return sha256(json.dumps(sorted(items, key=lambda x: x['path']),
                             sort_keys=True, separators=(',', ':')).encode())


def measure(cli, root):
    # The timing process reports the peak for this child alone, excluding Git,
    # Python validation and previous measurements.
    mac = sys.platform == 'darwin'
    flags = ['-l'] if mac else ['-f', '%M peak_kib']
    start = time.monotonic()
    run = subprocess.run(['/usr/bin/time', *flags, cli, '--config', 'lint.toml', '--format', 'json'],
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
    sites = Counter((f['ruleId'], f['severity'], f['scope'],
                     json.dumps(f['location'], sort_keys=True)) for f in report['findings'])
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


def evaluate(name, repo, uvm, cli, count):
    revision = REVISIONS[name]
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        prepare(repo, revision, uvm, root)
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
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error('--repeat must be positive')
    try:
        cli = args.cli.resolve(strict=True)
        result = {key: evaluate(key, getattr(args, key), args.uvm_src, cli, args.repeat)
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
