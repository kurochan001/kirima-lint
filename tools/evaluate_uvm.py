#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Reproduce the UVM rule evaluation from a local kirimasim-uvm-tests checkout."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CONFIG = ROOT / 'examples/uvm-contracts.toml'
# Include comments in this broad prefilter. Only the bound AST produces findings.
CANDIDATE = re.compile(
    r'\buvm_field_op\b|\b(?:un)?pack_field(?:_int)?\s*\(|\b(?:finish|start)_item\s*\('
    r'|"default_sequence"|\buvm_tlm_(?:n?b)_target_socket\b|\buvm_reg_mem_built_in_seq\b')
KIRIMA_CONFIG = ROOT / 'examples/tb-kirima-uvm.toml'
KIRIMA_CANDIDATE = re.compile(
    r'\b(?:uvm_is_match|set_show_max|set_response_queue_error_report_enabled|'
    r'set_response_queue_depth|set_frontdoor|set_value_size|pop_front|pop_back|'
    r'begin_tr|accept_tr|disable_recording|enable_recording)\s*\('
    r'|\buvm_config_db\b|\.\s*(?:kind|n_bits)\b')
# The pinned Kirima controls provide these alternatives for Accellera 2020.3.2.
# Preserve the unmodified run and report the compatibility run separately.
OFFICIAL_VARIANTS = {
    'abstract': 'ABSTRACT_OFFICIAL', 'active_policy': 'ACTIVE_POLICY_OFFICIAL',
    'decls': 'DECLS_OFFICIAL', 'hdl_api': 'HDL_API_MEMBERS',
    'predictor_name': 'PREDICTOR_NAME_OFFICIAL', 'seq_api': 'SEQ_API_VARIABLES',
    'sqr_if_default': 'SQR_IF_OFFICIAL', 'type_id': 'TYPE_ID_OFFICIAL',
    'unpack_enum': 'UNPACK_ENUM_OFFICIAL',
}
LIBRARIES = {'2020.3.2': [], '2020.3.2-kirima-1-fix': ['-D', 'KIRIMA_UVM_FIX_ALL']}
# KL-TB-054 also reads the library, so compare the release that changed the
# Kirima macros with the one before it.
SUITE_CONFIG = ROOT / 'examples/tb-uvm-suite.toml'
SUITE_LIBRARIES = {**LIBRARIES, '2020.3.2-kirima-2-fix': ['-D', 'KIRIMA_UVM_FIX_ALL']}


def select(suite, candidate=CANDIDATE):
    tests = suite / 'tests'
    files = sorted(tests.glob('*/test_*.sv'))
    cases = {}
    for source in files:
        text = source.read_text(encoding='utf-8')
        if not candidate.search(text):
            continue
        helpers = []
        for row in re.findall(r'^:files: (.*)$', text, re.MULTILINE):
            for name in row.split():
                path = (source.parent / name).resolve(strict=True)
                if path.suffix in ('.cpp', '.h') and path.is_relative_to(suite / 'tools'):
                    continue  # DPI sources are not inputs to the SV frontend.
                if not path.is_relative_to(tests) or path.suffix not in ('.sv', '.svh'):
                    raise ValueError(f'Invalid helper in {source}: {name}')
                helpers.append(path.relative_to(suite))
        cases[source.relative_to(suite)] = helpers
    if not cases:
        raise ValueError('No UVM cases found in the given checkout')
    return len(files), cases


def measure(args, cases, version, config=CONFIG, variants=None):
    src = Path('third_party/uvm') / version / 'src'
    package = src / 'uvm_pkg.sv'
    if not (args.suite / package).is_file():
        raise FileNotFoundError(args.suite / package)
    cmd = [args.binary, '--config', config, '--format', 'json', '--timescale', '1ns/1ps',
           '--external-dir', src, '-I', src, '-D', 'UVM_NO_DPI', *SUITE_LIBRARIES[version], package]

    def batch(paths):
        helpers = dict.fromkeys(helper for p in paths for helper in cases[p])
        includes = dict.fromkeys(p.parent for p in helpers if p.suffix == '.svh')
        options = [arg for directory in includes for arg in ('-I', directory)]
        if variants:
            for path in paths:
                options.extend(('-D', variants[path]))
        units = [p for p in helpers if p.suffix == '.sv']
        run = subprocess.run([*cmd, *options, *units, *paths], cwd=args.suite, capture_output=True,
                             encoding='utf-8', timeout=180)
        if run.returncode not in (0, 1, 2):
            raise RuntimeError(f'{paths[0]}: exit {run.returncode}: {run.stderr[:500]}')
        report = json.loads(run.stdout)
        if not report['complete']:
            # Do not lose the other tests when one negative case fails to compile.
            if len(paths) > 1:
                half = len(paths) // 2
                return batch(paths[:half]) + batch(paths[half:])
            errors = [f['ruleId'] for f in report['findings'] if f['severity'] == 'error']
            return [(str(paths[0]), errors, [])]
        hits = []
        for f in report['findings']:
            if f['ruleId'] in report['configuration']['optionalChecks']:
                loc = f['location']
                hits.append((f['ruleId'], f['scope'], loc['path'], loc['line'], loc['column']))
        return [(None, [], hits)]

    paths = list(cases)
    groups = [paths[i:i + args.batch_size] for i in range(0, len(paths), args.batch_size)]
    incomplete = {}
    sites = set()
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for group in pool.map(batch, groups):
            for path, errors, hits in group:
                if path:
                    incomplete[path] = errors
                sites.update(hits)
    return {'completeFiles': len(paths) - len(incomplete), 'incomplete': incomplete,
            'projectFilesWithFindings': len({p for _, scope, p, _, _ in sites if scope == 'project'}),
            'uniqueSitesByRule': dict(sorted(Counter(s[0] for s in sites).items())),
            'sites': sorted(sites)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', type=Path, help='checkout with both pinned UVM libraries installed')
    parser.add_argument('--kirima-uvm', type=Path,
                        help='evaluate KL-UVM-010..021 on this checkout and selected suite files')
    parser.add_argument('--suite-checks', action='store_true',
                        help='evaluate KL-TB-054 and KL-UVM-025..030 on every suite test')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    parser.add_argument('--jobs', type=int, default=1)
    parser.add_argument('--batch-size', type=int, default=24)
    args = parser.parse_args()
    if args.batch_size < 1 or args.jobs < 1:
        parser.error('jobs and batch size must be positive')
    args.suite = args.suite.resolve(strict=True)
    args.binary = args.binary.resolve(strict=True)
    if args.suite_checks:
        count, cases = select(args.suite, re.compile(''))
        results = {v: measure(args, cases, v, SUITE_CONFIG) for v in SUITE_LIBRARIES}
        print(json.dumps({'scanned': count, 'selected': len(cases), 'libraries': results},
                         indent=2))
        return
    if args.kirima_uvm:
        checks = args.kirima_uvm.resolve(strict=True) / 'checks'
        controls = {Path(os.path.relpath(p, args.suite)): [] for p in sorted(checks.glob('*.sv'))}
        if not controls:
            parser.error('no SystemVerilog controls found under checks/')
        count, cases = select(args.suite, KIRIMA_CANDIDATE)
        results = {v: {'controls': measure(args, controls, v, KIRIMA_CONFIG),
                       'suite': measure(args, cases, v, KIRIMA_CONFIG)} for v in LIBRARIES}
        official = results['2020.3.2']
        variants = {p: OFFICIAL_VARIANTS[p.name.removesuffix('_controls.sv')] for p in controls
                    if str(p) in official['controls']['incomplete']
                    and p.name.removesuffix('_controls.sv') in OFFICIAL_VARIANTS}
        if variants:
            retry = measure(args, {p: [] for p in variants}, '2020.3.2', KIRIMA_CONFIG, variants)
            retry['defines'] = {str(path): macro for path, macro in variants.items()}
            official['officialVariants'] = retry
        print(json.dumps({'controls': len(controls), 'scanned': count, 'selected': len(cases),
                          'libraries': results}, indent=2))
        return
    count, cases = select(args.suite)
    results = {version: measure(args, cases, version) for version in LIBRARIES}
    print(json.dumps({'scanned': count, 'selected': len(cases), 'libraries': results}, indent=2))


if __name__ == '__main__':
    main()
