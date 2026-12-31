# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare unmodified projects and score separately labelled RTL review cases."""
from collections import Counter
import json
from pathlib import Path
import re

from verify_report import sha256


RULES = tuple(f'KL-RTL-{n:03}' for n in range(15, 31))
OPTIONS = tuple(arg for rule in RULES for arg in ('--check', rule))
FIXTURE = Path(__file__).resolve().parents[1] / 'tests/projects/rtl_review.sv'
PROBE = 'rtl/kl_recorder_review.sv'


def finding_sites(report):
    """Preserve multiplicity without depending on configuration-specific fingerprints."""
    return Counter((f['ruleId'], f['severity'], f['scope'],
                    json.dumps(f['location'], sort_keys=True)) for f in report['findings'])


def compare(before, after):
    """Count site additions and removals, even when totals happen to match."""
    if not before['complete'] or not after['complete']:
        raise ValueError('incomplete RTL comparison')
    for key in ('tool', 'profile', 'inputs', 'setupFiles'):
        if before.get(key) != after.get(key):
            raise ValueError(f'RTL comparison changed {key}')
    config = before['configuration']
    checks = set(config['optionalChecks'])
    if checks.intersection(RULES) or after['configuration'] != dict(
            config, optionalChecks=sorted(checks.union(RULES))):
        raise ValueError('expected only the 16 RTL checks to change')

    old, new = finding_sites(before), finding_sites(after)
    changes = []
    counts = {rule: dict(before=0, after=0, added=0, removed=0) for rule in RULES}
    for key in sorted(old.keys() | new.keys()):
        rule, severity, scope, location = key
        delta = new[key] - old[key]
        if rule in counts:
            row = counts[rule]
            row['before'] += old[key]
            row['after'] += new[key]
            row['added'] += max(0, delta)
            row['removed'] += max(0, -delta)
        if delta:
            # Include changes to other rules, e.g. a replaced int-bool-conv warning.
            changes.append(dict(ruleId=rule, severity=severity, scope=scope,
                                location=json.loads(location), delta=delta))

    def summary(report):
        return dict(configSha256=report['configSha256'], gate=report['gate'],
                    findings=len(report['findings']))

    return dict(before=summary(before), after=summary(after), byRule=counts, changedSites=changes)


def labels(source):
    """Bind design intent to a unique token on the annotated line (byte columns)."""
    cases = {}
    for line, raw in enumerate(source.splitlines(), 1):
        code, sep, annotation = raw.partition(b'// review ')
        if not sep:
            continue
        match = re.fullmatch(rb'(\d{3}) (action|intentional|control) (\S+)', annotation)
        if not match:
            raise ValueError(f'invalid review annotation at line {line}')
        number, intent, token = match.groups()
        rule = 'KL-RTL-' + number.decode()
        if rule not in RULES or code.count(token) != 1:
            raise ValueError(f'invalid rule or ambiguous review token at line {line}')
        column = code.index(token) + 1
        cases[rule, line, column, column + len(token)] = intent.decode()
    if not cases:
        raise ValueError('no RTL review cases')
    return cases


def score(report, source, instance):
    """Classify complete, bound probes only. Never infer intent on the original RTL."""
    if not report['complete'] or not set(RULES).issubset(report['configuration']['optionalChecks']):
        raise ValueError('incomplete RTL review or missing checks')
    if not any(i['path'] == PROBE and i.get('role') == 'rtl' and i['sha256'] == sha256(source)
               for i in report['inputs']):
        raise ValueError('RTL review input missing or changed')
    cases = labels(source)
    observed = set()
    for f in report['findings']:
        loc = f['location']
        if f['ruleId'] not in RULES or not loc or loc.get('path') != PROBE:
            continue
        site = (f['ruleId'], loc['line'], loc['column'], loc.get('endColumn'))
        expected = 'warning' if f['ruleId'] == 'KL-RTL-028' else 'advice'
        paths = f.get('instances', [])
        if (site not in cases or site in observed or loc.get('endLine') != loc['line'] or
                f['scope'] != 'project' or f.get('role') != 'rtl' or f['severity'] != expected or
                not paths or any(p != instance and not p.startswith(instance + '.') for p in paths)):
            raise ValueError(f'unexpected RTL review finding at {site}')
        observed.add(site)
    if not observed:
        raise ValueError('no evidence that the RTL review instance was analyzed')

    outcomes = {'action': ('missed', 'actionable'), 'intentional': ('quietIntentional', 'intentional'),
                'control': ('quietControl', 'controlHit')}
    rows = {rule: {key: [] for pair in outcomes.values() for key in pair} for rule in RULES}
    for site, intent in cases.items():
        outcome = outcomes[intent][site in observed]
        rows[site[0]][outcome].append(site[1])
    untested = [rule for rule, row in rows.items() if not row['actionable'] and not row['missed']]
    totals = {key: sum(len(row[key]) for row in rows.values()) for pair in outcomes.values()
              for key in pair}
    return dict(byRule=rows, totals=totals, untested=untested)


def review(cli, root, baseline, measure):
    """Run the paired comparison before introducing any probe into a disposable archive."""
    enabled, _, _ = measure(cli, root, OPTIONS)
    comparison = compare(baseline, enabled)
    top = baseline['configuration']['top']
    if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_$]*', top):
        raise ValueError('expected a simple project top')
    original = FIXTURE.read_bytes()
    source = original + f'\nbind {top} kl_recorder_review kl_review_i();\n'.encode()
    path = root / PROBE
    out = path.open('xb')
    try:
        with out:
            out.write(source)
        bound, _, _ = measure(cli, root, (*OPTIONS, PROBE))
        probe = score(bound, source, top + '.kl_review_i')
    finally:
        path.unlink()
    probe.update(fixtureSha256=sha256(original), configSha256=bound['configSha256'])
    return dict(comparison=comparison, probe=probe)
