# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""SARIF 2.1.0 mapping and optional validation against the pinned OASIS schema."""
import hashlib
import json
import os
from pathlib import Path
import unittest
from urllib.parse import quote

from harness import CASES, CliTestCase, ids
from range_matrix import configurations, examples
from test_saved import selection, verify


class SarifTest(CliTestCase):
    validator = None

    @classmethod
    def setUpClass(cls):
        path = os.getenv('KL_SARIF_SCHEMA')
        if path:
            from jsonschema import Draft7Validator
            data = Path(path).read_bytes()
            if hashlib.sha256(data).hexdigest() != (
                    'ad6db49878699b091f3eeb765b6e29e92a34bad4da88664d000c923b549c3a25'):
                raise ValueError('unexpected SARIF schema revision')
            schema = json.loads(data)
            Draft7Validator.check_schema(schema)
            cls.validator = Draft7Validator(schema)

    def sarif(self, code, *args):
        return self.both_formats(code, *args)[1]

    def both_formats(self, code, *args):
        p = self.invoke(*args, '--format', 'sarif')
        self.assertEqual(p.returncode, code, (p.stderr, p.stdout))
        self.assertEqual(p.stderr, '')
        log = json.loads(p.stdout)
        if self.validator:
            self.validator.validate(log)
        self.assertEqual(log['version'], '2.1.0')
        run, = log['runs']
        invocation, = run['invocations']
        self.assertEqual(invocation['exitCode'], code)
        self.assertEqual(invocation['executionSuccessful'], code < 2)
        self.assertEqual(run['columnKind'], 'utf16CodeUnits')
        self.assertEqual(run['tool']['driver']['name'], 'kirima-lint')
        props = run['properties']
        native = self.check(code, *args)
        for field in ['profile', 'checks', 'counts', 'clean', 'complete', 'gate', 'configSha256']:
            self.assertEqual(props.get(field), native.get(field))
        rules = [rule['id'] for rule in run['tool']['driver']['rules']]
        self.assertEqual(rules, list(dict.fromkeys(ids(native))))
        self.assertEqual([r['ruleId'] for r in run['results']], ids(native))
        for result, finding in zip(run['results'], native['findings']):
            self.assertEqual(rules[result['ruleIndex']], result['ruleId'])
            self.assertEqual(result['properties']['status'], finding['status'])
            level = 'note' if finding['severity'] == 'advice' else finding['severity']
            self.assertEqual(result['level'], level)
            if 'fingerprint' in finding:
                self.assertEqual(result['partialFingerprints']['kirimaLint/v1'], finding['fingerprint'])
            self.assertNotIn('fixes', result)
        return native, run

    def test_editor_and_sarif_ranges(self):
        def physical(loc):
            start, end = loc['start'], loc['end']
            return dict(artifactLocation=dict(uri=quote(loc['path']), uriBaseId='%SRCROOT%'),
                        region=dict(startLine=start['line']+1, startColumn=start['character']+1,
                                    endLine=end['line']+1, endColumn=end['character']+1))

        filename = '資料 🎲.sv'
        full = os.getenv('KL_FULL_MATRIX') == '1'
        for config in configurations(full):
            for args, raw, rules in examples(*config):
                with self.subTest(config=config, profile=args[1], rules=rules):
                    if config[-1] == 'header':
                        (self.work / '制約.svh').write_bytes(raw)
                        raw = ('`include "制約.svh"' + config[3]).encode()
                    (self.work / filename).write_bytes(raw)
                    native, run = self.both_formats(int(bool(rules)), *args, filename)
                    self.assertCountEqual(ids(native), rules)
                    view = verify(native, selection(native), self.work)
                    for f, result in zip(view['findings'], run['results']):
                        for field, locs in [('locations', [f['location']]),
                                            ('relatedLocations', f['relatedLocations'])]:
                            self.assertEqual([physical(loc) for loc in locs if 'path' in loc],
                                             [x['physicalLocation'] for x in result.get(field, [])])

    def test_utf16_and_uri(self):
        name = '検査 #1% /file.sv'
        prefix = 'module m; logic a,b; initial /* 日本語🐈 */ if ('
        expr = 'a !=\r\n\tb'
        raw = ('\ufeff' + prefix + expr + ') $error; endmodule\r\n').encode()
        path = self.work / name
        path.parent.mkdir()
        path.write_bytes(raw)
        run = self.sarif(1, '--profile', 'tb', '--lang', 'ja', name)
        f, = run['results']
        physical = f['locations'][0]['physicalLocation']
        self.assertEqual(physical['artifactLocation'], dict(uri=quote(name), uriBaseId='%SRCROOT%'))
        self.assertEqual(physical['region'], dict(startLine=1, endLine=2, endColumn=3,
                                                  startColumn=len(prefix.encode('utf-16-le'))//2+1))
        self.assertEqual([link['id'] for link in f['relatedLocations']], [1, 2])
        self.assertIn('message', f['relatedLocations'][0])

    def test_escaped_format_link(self):
        prefix = 'module m; int a[int]; initial $display("結果🎲 %% '
        spec = r'\045\142'
        src = self.write(prefix + spec + '", a.exists(5)); endmodule')
        item, = self.sarif(0, '--profile', 'tb', src)['results']
        link, = item['relatedLocations']
        start = len(prefix.encode('utf-16-le')) // 2 + 1
        self.assertEqual(link['physicalLocation']['region'],
                         dict(startLine=1, startColumn=start, endLine=1, endColumn=start+len(spec)))

    def test_unmatched_parameter_is_incomplete(self):
        path = self.write('module top #(parameter int WIDTH=8)(); endmodule')
        run = self.sarif(2, '--top', 'top', '-GWIDHT=8', path)
        self.assertEqual(run['properties']['gate'], 'incomplete')
        item, = run['results']
        self.assertEqual(item['ruleId'], 'KL-ELAB')
        self.assertEqual(item['level'], 'error')
        self.assertNotIn('locations', item)

    def test_profiles_and_notes(self):
        rtl = self.write((CASES / 'shift.sv').read_text(), 'rtl/m.sv')
        tb = self.write((CASES / 'cross.sv').read_text(), 'tb/m.sv')
        args = ('--profile', 'mixed', '--rtl-dir', 'rtl', '--tb-dir', 'tb',
                '--check', 'KL-COV-001', rtl, tb)
        run = self.sarif(1, *args)
        self.assertEqual([f['properties']['role'] for f in run['results']], ['rtl', 'tb'])
        self.assertEqual([f['level'] for f in run['results']], ['warning', 'note'])
        run = self.sarif(0, '--profile', 'tb', '--check', 'KL-COV-001', tb)
        self.assertFalse(run['properties']['clean'])
        empty = self.sarif(0, self.write('module m; endmodule'))
        self.assertTrue(empty['properties']['clean'])
        self.assertEqual(empty['results'], [])

    def test_incomplete_runs(self):
        for code, args in [(2, ('missing.sv',)), (2, ('--unsupported',)),
                           (2, (self.write('module broken( endmodule'),)),
                           (3, ('--tidy', 'NoSuchCheck', self.write('module a; endmodule', 'a.sv')))]:
            with self.subTest(code=code, args=args):
                run = self.sarif(code, *args)
                self.assertEqual(run['properties']['gate'], 'incomplete')
                self.assertTrue(run['invocations'][0]['toolExecutionNotifications'])

    def test_policy(self):
        args = ('--profile', 'tb', self.write((CASES / 'compare.sv').read_text()))
        baseline = self.invoke(*args, '--format', 'baseline').stdout
        base = self.write(baseline, 'base.json')
        known, = self.sarif(0, *args, '--baseline', base)['results']
        self.assertEqual(known['baselineState'], 'unchanged')
        self.assertNotIn('suppressions', known)
        entry, = json.loads(baseline)['entries']
        record = dict(entry, reviewer='reviewer', expires='9999-12-31', reason='Control case')
        waiver = self.write(json.dumps({'schema': 'kirima-lint.waivers/1', 'entries': [record]}),
                            'waivers.json')
        waived, = self.sarif(0, *args, '--waivers', waiver)['results']
        self.assertEqual(waived['suppressions'], [dict(kind='external', status='accepted',
                                                       justification='Control case')])

    def test_macro_argument_links_without_primary_range(self):
        src = self.write('`define F(fmt,x) $display(fmt,x)\n'
                         'module m(input bit sel); initial `F("🎲 %s",\n'
                         ' sel ? "YES" : "NO"); endmodule')
        f, = self.sarif(0, '--profile', 'tb', src)['results']
        self.assertNotIn('locations', f)
        self.assertEqual(f['properties']['unmappedReason'], 'macro')
        op, spec = [x['physicalLocation']['region'] for x in f['relatedLocations']]
        self.assertEqual(op, dict(startLine=3, endLine=3, startColumn=6, endColumn=7))
        self.assertEqual(spec['startLine'], 2)
        self.assertEqual(spec['endColumn'] - spec['startColumn'], 2)

    def test_keep_unmapped_results(self):
        src = self.write('`define X(a,b) if (a != b) $error;\n'
                         'module m; logic a,b; initial `X(a,b) endmodule')
        f, = self.sarif(1, '--profile', 'tb', src)['results']
        self.assertNotIn('locations', f)
        self.assertEqual(f['properties']['unmappedReason'], 'macro')
        outside, = self.sarif(1, CASES / 'shift.sv')['results']
        self.assertNotIn('locations', outside)

    def test_messages_cannot_create_placeholders(self):
        r = self.sarif(2, 'bad{0}[name](x).sv')
        msg = r['results'][0]['message']['text']
        self.assertIn(r'bad{{0}}\[name\](x).sv', msg)


if __name__ == '__main__':
    unittest.main()
