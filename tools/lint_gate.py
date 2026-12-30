#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run or recheck a project lint gate. This command never runs DUT tests."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys

from verify_report import IDENTITY, parse_report, read_verified, sha256, verify


def save_new(path, data):
    with path.open('xb') as stream:
        stream.write(data)


def run(args):
    if args.timeout <= 0:
        raise ValueError('timeout must be positive')
    root = args.root.resolve(strict=True)
    out = args.out.resolve()
    cli = args.cli.resolve(strict=True)
    if not cli.is_file():
        raise ValueError('expected a lint executable')
    out.mkdir(parents=True, exist_ok=False)
    command = [cli, '--format', 'json', '--config', args.config, '--lang', args.lang]
    for key in ['baseline', 'waivers']:
        value = getattr(args, key)
        if value:
            command.extend(['--' + key, value])
    proc = subprocess.run(command, cwd=root, capture_output=True,
                          stdin=subprocess.DEVNULL, timeout=args.timeout)
    if proc.stderr:
        save_new(out / 'stderr.txt', proc.stderr)
    save_new(out / 'report.json', proc.stdout)
    try:
        report = parse_report(proc.stdout)
    except ValueError as exc:
        raise RuntimeError('CLI returned an invalid report') from exc
    if proc.returncode != report['exitCode']:
        raise RuntimeError('CLI exit code mismatch')
    digest = sha256(proc.stdout)
    if report['complete']:
        # Pin the bytes returned by this specific process before accepting any
        # future report. Never create a receipt by opening an arbitrary report.
        selected = {k: report[k] for k in (*IDENTITY, 'inputs', 'setupFiles') if k in report}
        selected.update(reportSha256=digest, exitCode=proc.returncode)
        verify(report, selected, root)
        save_new(out / 'selected.json', (json.dumps(selected, indent=2) + '\n').encode())
    return report, digest


def recheck(args):
    report, _, digest = read_verified(args.report, args.selected, args.root, require_receipt=True)
    return report, digest


def summarize(report, digest):
    summary = {k: report[k] for k in ('complete', 'clean', 'gate', 'exitCode', 'profile',
                                      'counts', 'configSha256') if k in report}
    summary['reportSha256'] = digest
    summary['statuses'] = dict(Counter(f['status'] for f in report['findings']))
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    launch = commands.add_parser('run', help='launch an explicitly selected CLI')
    launch.add_argument('--root', type=Path, required=True)
    launch.add_argument('--cli', type=Path, required=True)
    launch.add_argument('--config', required=True)
    launch.add_argument('--out', type=Path, required=True)
    launch.add_argument('--baseline')
    launch.add_argument('--waivers')
    launch.add_argument('--lang', choices=['en', 'ja'], default='en')
    launch.add_argument('--timeout', type=int, default=300, help='CLI timeout in seconds')
    check = commands.add_parser('check', help='verify an existing run without launching a tool')
    check.add_argument('--root', type=Path, required=True)
    check.add_argument('--selected', type=Path, required=True)
    check.add_argument('report', type=Path)
    args = parser.parse_args()
    try:
        report, digest = run(args) if args.command == 'run' else recheck(args)
        result = summarize(report, digest)
    except (ImportError, OSError, ValueError, KeyError, TypeError, AttributeError,
            RuntimeError, subprocess.SubprocessError, OverflowError) as exc:
        print(f'Cannot establish lint outcome: {exc}', file=sys.stderr)
        code = 2
        if isinstance(exc, (ImportError, subprocess.SubprocessError, RuntimeError)) or (
                args.command == 'run' and isinstance(exc, OSError) and not isinstance(exc, FileExistsError)):
            code = 3
        result = dict(complete=False, clean=False, gate='incomplete', exitCode=code)
    print(json.dumps({'lint': result}, indent=2))
    return result['exitCode']


if __name__ == '__main__':
    sys.exit(main())
