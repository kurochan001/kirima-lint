#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Read-only reference check for a saved kirima-lint report and a selected run."""
import argparse
from collections import Counter
from datetime import date, datetime, timezone
import hashlib
import json
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import sys


SCHEMA = Path(__file__).resolve().parents[1] / 'schemas/report.schema.json'
IDENTITY = ('tool', 'profile', 'configuration')


def unique(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError('duplicate field')
        obj[key] = value
    return obj


def reject_constant(value):
    raise ValueError('unexpected JSON number')


def decode_json(raw):
    return json.loads(raw.decode('utf-8-sig'), object_pairs_hook=unique,
                      parse_constant=reject_constant)


def read_json(path):
    return decode_json(path.read_bytes())


def parse_report(raw):
    from jsonschema import Draft202012Validator
    report = decode_json(raw)
    if not Draft202012Validator(read_json(SCHEMA)).is_valid(report):
        raise ValueError('invalid report schema')
    return report


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def config_hash(report):
    config = {k: report[k] for k in IDENTITY}
    raw = json.dumps(config, sort_keys=True, separators=(',', ':'), ensure_ascii=False)
    return sha256(raw.encode('utf-8'))


def workspace_path(root, name, *, directory=False):
    if directory and name == '.':
        return root
    path = PurePosixPath(name)
    if (not path.parts or path.is_absolute() or '..' in path.parts or name != str(path)
            or '\\' in name or PureWindowsPath(name).drive or ':' in name):
        raise ValueError('expected a normalized workspace path')
    target = (root / path).resolve(strict=True)
    if not target.is_relative_to(root) or not (target.is_dir() if directory else target.is_file()):
        raise ValueError('unexpected workspace path or file type')
    return target


def workspace_file(root, name):
    return workspace_path(root, name)


def check_bytes(root, entry, *, physical=False):
    path = workspace_file(root, entry['path'])
    if physical and path.relative_to(root).as_posix() != entry['path']:
        raise ValueError('physical input moved: ' + entry['path'])
    raw = path.read_bytes()
    if sha256(raw) != entry['sha256']:
        raise ValueError('input changed: ' + entry['path'])
    return raw


def resolve_header(root, parent, name, directories):
    """Mirror the default local-first search for literal workspace directories."""
    if (not name or PurePosixPath(name).is_absolute() or '\\' in name or ':' in name):
        raise ValueError('unsupported include spelling')
    for directory in (parent, *directories):
        if (PurePosixPath(directory).is_absolute() or
                any(c in directory for c in '*?[]\\:')):
            raise ValueError('unsupported include directory')
        candidate = root / directory / name
        try:
            target = candidate.resolve(strict=True)
        except (FileNotFoundError, NotADirectoryError):
            continue
        if not target.is_relative_to(root):
            raise ValueError('include outside workspace')
        if target.is_file():
            return target.relative_to(root).as_posix()
    raise ValueError('unresolved include: ' + name)


def check_roles(root, report):
    config = report['configuration']
    roles = config.get('roleDirs', {})
    external = set(config['externalDirs'])
    directories = set(roles) | external
    for name in directories:
        if workspace_path(root, name, directory=True) != root / name:
            raise ValueError('classification directory moved: ' + name)
    for alias, target in config.get('directoryAliases', {}).items():
        if (target not in directories or alias == target or
                workspace_path(root, alias, directory=True) != root / target):
            raise ValueError('directory alias changed: ' + alias)

    scopes = {}
    for entry in report['inputs']:
        path = entry['path']
        # Walk from the nearest ancestor to the project root. External
        # directories take precedence even over a more specific role.
        parents = [str(parent) for parent in PurePosixPath(path).parents]
        is_external = any(p in external for p in parents)
        scopes[path] = 'external' if is_external else 'project'
        if report['profile'] == 'mixed':
            role = next((roles[p] for p in parents if p in roles), 'unclassified')
            if entry['role'] != ('external' if is_external else role):
                raise ValueError('input classification changed: ' + path)
    return scopes


def check_includes(root, config, inputs):
    # Checking the previous header bytes alone misses a new higher-priority
    # match. Follow the graph from the actual source buffers, including cycles.
    aliases = config.get('sourceAliases', {})
    pending = [aliases.get(name, name) for name in config['sources']]
    edges = {item['path']: item.get('includes', []) for item in inputs}
    visited = set()
    while pending:
        path = pending.pop()
        if path in visited:
            continue
        visited.add(path)
        parent = str(PurePosixPath(path).parent)
        for edge in edges[path]:
            if edge.get('system') or edge['path'] not in edges:
                raise ValueError('unverified include')
            current = resolve_header(root, parent, edge['name'], config['includeDirs'])
            if current != edge['path']:
                raise ValueError('include resolution changed: ' + edge['name'])
            pending.append(current)
    if visited != edges.keys():
        raise ValueError('missing include provenance')


class Document:
    """Convert original byte positions to zero-based UTF-16 positions."""
    def __init__(self, raw):
        # One invalid byte means that the file uses another encoding. Text that
        # happens to decode elsewhere in it is not reliable either, so only
        # positions after plain ASCII on their line can be converted.
        try:
            raw.decode('utf-8')
            self.utf8 = True
        except UnicodeDecodeError:
            self.utf8 = False
        self.lines = re.split(rb'\r\n?|\n', raw)
        self.bom = 3 if raw.startswith(b'\xef\xbb\xbf') else 0

    def point(self, line, column):
        """Return None if the characters before a valid position cannot be counted."""
        if type(line) is not int or type(column) is not int or not 1 <= line <= len(self.lines):
            raise ValueError('invalid line or column')
        content = self.lines[line - 1]
        start = self.bom if line == 1 else 0
        if not start <= column - 1 <= len(content):
            raise ValueError('column outside line')
        if not self.utf8 and not content[start:column - 1].isascii():
            return None
        prefix = content[start:column - 1].decode('utf-8')
        return {'line': line - 1, 'character': len(prefix.encode('utf-16-le')) // 2}


def position(documents, location):
    if location is None:
        return {'reason': 'no-location'}
    if 'unmappedReason' in location:
        return {'reason': location['unmappedReason']}
    name = location['path']
    if name not in documents:
        raise ValueError('location outside verified inputs')
    doc = documents[name]
    begin = location['line'], location['column']
    end = location['endLine'], location['endColumn']
    if end <= begin:
        raise ValueError('empty or reversed range')
    start, stop = doc.point(*begin), doc.point(*end)
    if start is None or stop is None:
        return {'reason': 'source-encoding'}
    return {'path': name, 'start': start, 'end': stop}


def check_remedies(finding, documents):
    """Accept only supported previews derived from the verified source text."""
    if 'remedies' not in finding:
        return
    loc = finding['location']
    if (finding['ruleId'] != 'KL-TB-001' or finding['origin'] != 'kirima-lint'
            or finding['severity'] != 'warning' or finding.get('role', 'tb') != 'tb'
            or finding['status'] != 'new' or finding.get('scope') != 'project'
            or not loc or 'unmappedReason' in loc or loc['line'] != loc['endLine']):
        raise ValueError('unsupported remedy target')
    line = documents[loc['path']].lines[loc['line'] - 1]
    text = line[loc['column'] - 1:loc['endColumn'] - 1].decode()
    name = r'([A-Za-z_][A-Za-z0-9_$]*)'
    match = re.fullmatch(name + r'[ \t]*!=[ \t]*' + name, text)
    if not match or match[1] == match[2]:
        raise ValueError('unsupported comparison')
    a, b = match.groups()
    mismatch = f'{a} !== {b}'
    expected = {'reject-unknown': f'$isunknown({{{a}, {b}}}) || ({mismatch})',
                'match-unknown': mismatch}
    for item in finding['remedies']:
        if item['original'] != text or expected.pop(item['id'], None) != item['replacement']:
            raise ValueError('unsupported change')


def policy_entries(root, config):
    entries = {}
    for kind, entry in config.get('policyFiles', {}).items():
        policy = decode_json(check_bytes(root, entry))
        if (kind not in ('baseline', 'waivers') or set(policy) != {'schema', 'entries'}
                or policy['schema'] != f'kirima-lint.{kind}/1'
                or not isinstance(policy['entries'], list)):
            raise ValueError('unexpected policy schema')
        fields = {'ruleId', 'fingerprint'}
        if kind == 'waivers':
            fields.update(('expires', 'reason', 'reviewer'))
        for item in policy['entries']:
            if (not isinstance(item, dict) or set(item) != fields
                    or not all(isinstance(v, str) and v.strip(' \t\r\n') for v in item.values())
                    or not re.fullmatch('[0-9a-f]{32}', item['fingerprint'])):
                raise ValueError('unexpected policy entry')
            key = item['ruleId'], item['fingerprint']
            if key in entries:
                raise ValueError('duplicate or overlapping policy entry')
            if kind == 'waivers':
                expires = date.fromisoformat(item['expires'])
                if expires.isoformat() != item['expires']:
                    raise ValueError('unexpected waiver date')
            entries[key] = item
    return entries


def check_policy(root, config, findings):
    entries = policy_entries(root, config)
    today = datetime.now(timezone.utc).date().isoformat()
    # One review applies to exactly one finding. Recompute this even when
    # the caller is loading an editor fixture without a saved report digest.
    counts = Counter((f['ruleId'], f['fingerprint']) for f in findings if 'fingerprint' in f)
    for finding in findings:
        status = finding['status']
        key = finding['ruleId'], finding.get('fingerprint')
        entry = entries.get(key)
        if status != 'waived' and 'waiver' in finding:
            raise ValueError('unexpected waiver record')
        if counts[key] > 1:
            if status != 'new':
                raise ValueError('ambiguous policy match')
            continue
        expired = entry is not None and 'expires' in entry and entry['expires'] < today
        if status == 'new':
            if entry and not expired:
                raise ValueError('missing policy match')
            continue
        if status == 'known-debt':
            if not entry or 'expires' in entry:
                raise ValueError('unknown baseline entry')
        else:
            if not entry or 'expires' not in entry or entry != finding['waiver']:
                raise ValueError('unknown waiver')
            if expired:
                raise ValueError('waiver expired since analysis')


def verify(report, selected, workspace):
    """Check a schema-validated report against independently retained run data."""
    if not report['complete']:
        raise ValueError('analysis incomplete')
    if any(report[k] != selected[k] for k in (*IDENTITY, 'inputs')):
        raise ValueError('selected configuration or input list does not match')
    if selected.get('setupFiles', []) != report.get('setupFiles', []):
        raise ValueError('selected configuration files do not match')
    if config_hash(selected) != report['configSha256']:
        raise ValueError('configuration digest mismatch')
    checks = report['checks']
    config = report['configuration']
    common_only = report['profile'] == 'mixed' and not any(
        item.get('role') in ('rtl', 'tb') for item in report['inputs'])
    expected = {'compilation': 'complete', 'analysis': 'complete',
                'rules': 'disabled' if common_only else 'complete',
                'tidy': 'complete' if config['tidy'] else 'disabled',
                'timeOrder': 'complete' if config['timeOrder'] else 'disabled'}
    if any(checks.get(k) != v for k, v in expected.items()):
        raise ValueError('inconsistent check status')
    root = workspace.resolve(strict=True)
    documents = {}
    for item in report['inputs']:
        name = item['path']
        if name in documents:
            raise ValueError('duplicate input')
        documents[name] = Document(check_bytes(root, item, physical=True))
    aliases = config.get('sourceAliases', {})
    if not config['sources'] or not aliases.keys() <= set(config['sources']):
        raise ValueError('unverified source')
    for name in config['sources']:
        actual = aliases.get(name, name)
        if actual not in documents:
            raise ValueError('unverified source')
        if name in aliases and (name == actual or workspace_file(root, name) != root / actual):
            raise ValueError('source alias changed: ' + name)
    scopes = check_roles(root, report)
    check_includes(root, config, report['inputs'])
    for entry in report.get('setupFiles', []):
        check_bytes(root, entry)
    findings = report['findings']
    check_policy(root, config, findings)
    for scope in ('project', 'external'):
        if report['counts'][scope] != sum(f['scope'] == scope for f in findings):
            raise ValueError('inconsistent finding count')
    failed = any(f['status'] == 'new' and f['severity'] != 'advice' for f in findings)
    if report['clean'] != (not findings) or report['exitCode'] != int(failed):
        raise ValueError('inconsistent outcome')
    results = []
    roles = {item['path']: item.get('role') for item in report['inputs']}
    for finding in findings:
        loc = position(documents, finding['location'])
        # The file is known even if its encoding hides the column.
        name = (finding['location']['path'] if loc.get('reason') == 'source-encoding'
                else loc.get('path'))
        if name is not None and finding['scope'] != scopes[name]:
            raise ValueError('inconsistent finding scope')
        if name is not None and finding.get('role') != roles[name]:
            raise ValueError('inconsistent finding role')
        if 'remedies' in finding and report['profile'] == 'rtl':
            raise ValueError('unexpected RTL remedy')
        check_remedies(finding, documents)
        item = {k: finding[k] for k in ('ruleId', 'origin', 'severity', 'scope', 'role', 'status')
                if k in finding}
        item.update(location=loc, relatedLocations=[position(documents, link)
                                                    for link in finding['relatedLocations']],
                    availableRemedies=[r['id'] for r in finding.get('remedies', [])
                                       if 'path' in loc])
        results.append(item)
    return {'gate': report['gate'], 'findings': results}


def read_verified(report_path, selection_path, workspace, *, require_receipt=False):
    raw = report_path.read_bytes()
    selected = read_json(selection_path)
    report = parse_report(raw)
    digest = sha256(raw)
    if require_receipt or 'reportSha256' in selected:
        if digest != selected.get('reportSha256'):
            raise ValueError('saved report digest mismatch')
        if report['exitCode'] != selected.get('exitCode'):
            raise ValueError('CLI exit code mismatch')
    return report, verify(report, selected, workspace), digest


def preview(report, view, number, choice):
    """Select a single, already verified change. Never edit or open the document."""
    if not 1 <= number <= len(report['findings']):
        raise ValueError('finding number outside report')
    finding = report['findings'][number - 1]
    loc = view['findings'][number - 1]['location']
    item = next((v for v in finding.get('remedies', []) if v['id'] == choice), None)
    if item is None or 'path' not in loc:
        raise ValueError('requested preview is unavailable for this finding')
    hashes = {entry['path']: entry['sha256'] for entry in report['inputs']}
    return {'gate': view['gate'], 'finding': number, 'ruleId': finding['ruleId'],
            'configSha256': report['configSha256'], 'inputSha256': hashes[loc['path']],
            'location': loc, 'remedy': {k: item[k] for k in
                                      ('id', 'intent', 'sideEffect', 'original', 'replacement')}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--selected', type=Path, required=True)
    parser.add_argument('--finding', type=int, help='one-based index in findings')
    parser.add_argument('--preview', choices=['reject-unknown', 'match-unknown'],
                        help='return only the chosen change without editing the file')
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    if (args.finding is None) != (args.preview is None):
        parser.error('provide both --finding and --preview')
    try:
        report, view, _ = read_verified(args.report, args.selected, args.root)
        if args.preview:
            view = preview(report, view, args.finding, args.preview)
    except ImportError:
        parser.error('install jsonschema to validate reports')
    except (OSError, ValueError, KeyError, TypeError, AttributeError, RuntimeError) as exc:
        print(f'Cannot verify report: {exc}', file=sys.stderr)
        return 2
    print(json.dumps(view, indent=2))
    return 0


if __name__ == '__main__':
    sys.exit(main())
