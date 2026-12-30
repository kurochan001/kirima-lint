# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Shared fixtures and hostile or stale report inputs. Never launch an editor."""
from copy import deepcopy
import json
import subprocess
import sys
import unittest

from harness import ROOT, CliTestCase, Draft202012Validator
from test_editor import SAMPLES, config_digest, digest

sys.path.insert(0, str(ROOT / 'tools'))
from verify_report import Document, IDENTITY, read_json, verify, workspace_file


def selection(report):
    return {k: deepcopy(report[k]) for k in (*IDENTITY, 'inputs')}


class SavedTest(CliTestCase):
    def test_randomization_links(self):
        saved = SAMPLES / 'random'
        name = self.write((saved / 'stimulus.sv').read_text(), 'random/stimulus.sv')
        selected = read_json(saved / 'selected.json')
        views = []
        summaries = []
        for lang in ('ja', 'en'):
            report = self.check(1, '--lang', lang, '--profile', 'tb', name)
            self.assertEqual(read_json(saved / f'report.{lang}.json'), report)
            summaries.append([f['summary'] for f in report['findings']])
            views.append(verify(report, selected, SAMPLES))
        self.assertEqual(views[0], views[1])
        self.assertTrue(all(a and b and a != b for a, b in zip(*summaries)))

        def at(line, start, end):
            return dict(path=name, start=dict(line=line, character=start),
                        end=dict(line=line, character=end))

        stim, shadow = views[0]['findings']
        self.assertEqual(stim['ruleId'], 'KL-RAND-001')
        self.assertEqual(stim['location'], at(8, 24, 38))
        self.assertEqual(stim['relatedLocations'], [at(8, 16, 22)])
        self.assertEqual(shadow['ruleId'], 'KL-RAND-002')
        self.assertEqual(shadow['location'], at(9, 23, 25))
        self.assertEqual(shadow['relatedLocations'], [
            at(9, 18, 22), at(9, 26, 30), at(2, 19, 23), at(7, 24, 28)])

    def test_headers_from_both_source_orders(self):
        src = self.write('`ifdef ALT\n`include "alternate.svh"\n`else\n'
                         '`include "primary.svh"\n`endif\nmodule m; endmodule\n', 'rtl/top.sv')
        flag = self.write('`define ALT\n', 'flag.sv')
        order = self.write('flag.sv rtl/top.sv\n', 'alternate.f')
        for name in ('alternate', 'primary'):
            self.write('// ' + name + '\n', 'lib/' + name + '.svh')
        r = self.check(0, '--profile', 'tb', '--single-unit', '-Ilib', src, flag,
                       '--time-order', order)
        selected = dict(selection(r), setupFiles=r['setupFiles'])
        self.assertEqual(r['checks']['timeOrder'], 'complete')
        source, = [item for item in r['inputs'] if item['path'] == src]
        self.assertCountEqual(source['includes'], [
            dict(name='primary.svh', path='lib/primary.svh'),
            dict(name='alternate.svh', path='lib/alternate.svh')])
        verify(r, selected, self.work)
        self.write('// now shadows only the alternate order\n', 'rtl/alternate.svh')
        with self.assertRaisesRegex(ValueError, 'include resolution changed'):
            verify(r, selected, self.work)

    def test_include_shadowing(self):
        src = self.write('`include "deps.svh"\nmodule m; endmodule\n', 'rtl/a.sv')
        self.write('// initial\n', 'lib/deps.svh')
        (self.work / 'priority').mkdir()
        r = self.check(0, '-Ipriority', '-Ilib', src)
        selected = selection(r)
        verify(r, selected, self.work)
        for shadow in ('rtl/deps.svh', 'priority/deps.svh'):
            self.write('// initial\n', shadow)
            with self.assertRaisesRegex(ValueError, 'include resolution changed'):
                verify(r, selected, self.work)
            (self.work / shadow).unlink()
        self.write('// unrelated\n', 'priority/different.svh')
        verify(r, selected, self.work)

    def test_guarded_and_nested_includes(self):
        src = self.write('`define HEADER "outer.svh"\n`include `HEADER\n'
                         '`include "inner.svh"\nmodule m; endmodule\n', 'rtl/a.sv')
        outer = self.write('`include "inner.svh"\n', 'inc/outer.svh')
        inner = self.write('`ifndef INNER\n`define INNER\n`endif\n', 'inc/inner.svh')
        r = self.check(0, '-Iinc', src)
        by_path = {item['path']: item for item in r['inputs']}
        self.assertEqual(by_path[outer]['includes'], [dict(name='inner.svh', path=inner)])
        self.assertCountEqual(by_path[src]['includes'], [dict(name='outer.svh', path=outer),
                                                        dict(name='inner.svh', path=inner)])
        verify(r, selection(r), self.work)
        # The second read is normally skipped by the guard. Its search still matters.
        self.write('bad syntax\n', 'rtl/inner.svh')
        with self.assertRaisesRegex(ValueError, 'include resolution changed'):
            verify(r, selection(r), self.work)

    def test_include_graph(self):
        src = self.write('`include "../inc/main.svh"\nmodule m; endmodule\n', 'rtl/a.sv')
        self.write('`ifndef MAIN\n`define MAIN\n`include "main.svh"\n`endif\n', 'inc/main.svh')
        r = self.check(0, src)
        verify(r, selection(r), self.work)
        source, = [d for d in r['inputs'] if d['path'] == src]
        source.pop('includes')
        with self.assertRaisesRegex(ValueError, 'missing include provenance'):
            verify(r, selection(r), self.work)

    def test_include_directory_alias(self):
        src = self.write('`include "opts.svh"\nmodule m; endmodule\n', 'rtl/a.sv')
        for folder in ('one', 'two'):
            self.write('// identical\n', folder + '/opts.svh')
        link = self.work / 'inc'
        link.symlink_to('one', target_is_directory=True)
        r = self.check(0, '-Iinc', src)
        verify(r, selection(r), self.work)
        link.unlink()
        link.symlink_to('two', target_is_directory=True)
        with self.assertRaisesRegex(ValueError, 'include resolution changed'):
            verify(r, selection(r), self.work)

    def test_source_alias_binding(self):
        src = self.write('module top; endmodule\n', 'rtl/a.sv')
        alt = self.write('module other; endmodule\n', 'rtl/b.sv')
        link = self.work / 'selected.sv'
        link.symlink_to(src)
        for unit in ((), ('--single-unit',)):
            r = self.check(0, *unit, link.name, alt)
            self.assertEqual(r['configuration']['sourceAliases'], {link.name: src})
            self.assertEqual(r['configuration']['sources'], [link.name, alt])
            self.assertEqual([d['path'] for d in r['inputs']], [src, alt])
            selected = selection(r)
            verify(r, selected, self.work)
            # Both targets are still present and still match the recorded hashes.
            link.unlink()
            link.symlink_to(alt)
            with self.assertRaisesRegex(ValueError, 'source alias changed'):
                verify(r, selected, self.work)
            link.unlink()
            link.symlink_to(src)

    def test_source_directory_alias(self):
        src = self.write('module top; endmodule\n', 'rtl/a.sv')
        (self.work / 'selected').symlink_to('rtl', target_is_directory=True)
        r = self.check(0, '--profile', 'mixed', '--rtl-dir', 'rtl', 'selected/a.sv')
        self.assertEqual(r['configuration']['sourceAliases'], {'selected/a.sv': src})
        self.assertEqual(r['inputs'][0]['role'], 'rtl')
        verify(r, selection(r), self.work)
        (self.work / src).rename(self.work / 'copy.sv')
        (self.work / src).symlink_to('../copy.sv')
        with self.assertRaisesRegex(ValueError, 'physical input moved'):
            verify(r, selection(r), self.work)

    def test_saved_pairs(self):
        for profile, name, row, start, end in [
                ('tb', 'tb/check.sv', 2, 8, 18), ('rtl', 'rtl/shift.sv', 3, 13, 24)]:
            path = self.write((SAMPLES / name).read_text(), name)
            saved = SAMPLES / profile
            selected = read_json(saved / 'selected.json')
            views = []
            for lang in ['ja', 'en']:
                report = self.check(1, '--lang', lang, '--profile', profile, path)
                self.assertEqual(read_json(saved / f'report.{lang}.json'), report)
                views.append(verify(report, selected, SAMPLES))
            self.assertEqual(views[0], views[1])
            finding, = views[0]['findings']
            self.assertEqual(finding['location'], {
                'path': name, 'start': dict(line=row, character=start),
                'end': dict(line=row, character=end)})
            self.assertTrue(any(link['start']['line'] < row for link in finding['relatedLocations']))

    def test_unicode(self):
        line = 'a\t漢🐈'
        doc = Document(('\ufeff' + line + '\r\n\t式\rb\n').encode())
        self.assertEqual(doc.point(1, 4)['character'], 0)
        self.assertEqual(doc.point(1, 4+len(line.encode()))['character'], 5)
        self.assertEqual(doc.point(2, 5), dict(line=1, character=2))
        self.assertEqual(doc.point(3, 1), dict(line=2, character=0))
        self.assertEqual(doc.point(4, 1), dict(line=3, character=0))
        for pair in [(0, 1), (-1, 1), (1, 1), (1, 3), (1, 7), (1, 11),
                     (1, 14), (2, 0), (2, 6), (5, 1), (True, 4), (2, 1.0)]:
            with self.subTest(pair=pair), self.assertRaises(ValueError):
                doc.point(*pair)
        with self.assertRaises(ValueError):
            Document(b'\xff')

    def test_stale_or_incomplete(self):
        source = self.write('`include "vars.svh"\nmodule m; logic a,b; initial if (a != b) $fatal; endmodule')
        header = self.write('// v1', 'vars.svh')
        current = self.check(1, '--profile', 'tb', source)
        selected = selection(current)
        verify(current, selected, self.work)
        other = self.check(1, '--profile', 'tb', '-DALT', source)
        self.assertRaises(ValueError, verify, other, selected, self.work)
        for change in [dict(complete=False), dict(configSha256='0'*64), dict(inputs=[]),
                       dict(clean=True), dict(exitCode=0), dict(checks={'rules': 'failed'})]:
            self.assertRaises(ValueError, verify, {**current, **change}, selected, self.work)
        self.write('// v2', header)
        self.assertRaises(ValueError, verify, current, selected, self.work)
        self.write('// v1', header)
        self.write('module m; endmodule')
        self.assertRaises(ValueError, verify, current, selected, self.work)

    def test_links_to_header(self):
        source = self.write('module m;\n`include "declarations.svh"\n'
                            'initial if (a != b) $error; endmodule')
        self.write('logic a,b;\n', 'declarations.svh')
        r = self.check(1, '--profile', 'tb', source)
        v = verify(r, selection(r), self.work)
        locs = v['findings'][0]['relatedLocations']
        self.assertEqual([p['path'] for p in locs], ['declarations.svh']*2)
        self.assertEqual([p['start']['character'] for p in locs], [6, 8])
        loc = r['findings'][0]['relatedLocations'][1]
        loc['column'] = loc['endColumn']
        self.assertRaises(ValueError, verify, r, selection(r), self.work)

    def test_unverified_positions(self):
        src = self.write('`define CHECK(a,b) if (a != b) $error;\n'
                         'module m; logic x,y; initial `CHECK(x,y) endmodule\n')
        r = self.check(1, '--profile', 'tb', src)
        view = verify(r, selection(r), self.work)
        self.assertEqual(view['findings'][0]['location'], {'reason': 'macro'})
        r['findings'][0]['location'] = dict(path='other', line=1, column=1, endLine=1, endColumn=4)
        self.assertRaises(ValueError, verify, r, selection(r), self.work)

    def test_expired_and_unregistered_policy(self):
        src = self.write((SAMPLES / 'tb/check.sv').read_text())
        r = self.check(1, '--profile', 'tb', src)
        f, = r['findings']
        f.pop('remedies')
        f['status'] = 'known-debt'
        r.update(exitCode=0, gate='pass')
        with self.assertRaisesRegex(ValueError, 'unknown baseline entry'):
            verify(r, selection(r), self.work)
        f['status'] = 'waived'
        f['waiver'] = dict(ruleId=f['ruleId'], fingerprint=f['fingerprint'],
                           reviewer='team', reason='previous run', expires='2001-01-01')
        policy = json.dumps({'schema': 'kirima-lint.waivers/1', 'entries': [f['waiver']]})
        path = self.write(policy, 'waivers.json')
        r['configuration']['policyFiles'] = {'waivers': dict(path=path, sha256=digest(policy.encode()))}
        r['configSha256'] = config_digest(r)
        with self.assertRaisesRegex(ValueError, 'waiver expired'):
            verify(r, selection(r), self.work)

    def test_tampered_previews(self):
        r = read_json(SAMPLES / 'tb/report.en.json')
        selected = selection(r)
        for change in [dict(id='match-unknown'), dict(original='a != b'),
                       dict(replacement='1'), dict(replacement='got == exp')]:
            edited = deepcopy(r)
            edited['findings'][0]['remedies'][0].update(change)
            self.assertRaises(ValueError, verify, edited, selected, SAMPLES)

    def test_paths(self):
        root = (self.work / 'project')
        root.mkdir()
        out = self.work / self.write('x')
        (root / 'link').symlink_to(out)
        for name in ['link', '../input.sv', 'C:/input.sv', '/input.sv', './link',
                     '', '.', 'C:input.sv', 'x/../../input.sv', r'..\input.sv']:
            with self.subTest(path=name), self.assertRaises(ValueError):
                workspace_file(root, name)

    def test_policy_changes(self):
        src = self.write('module m; endmodule')
        base = self.write('{"schema":"kirima-lint.baseline/1","entries":[]}', 'base.json')
        r = self.check(0, '--baseline', base, src)
        verify(r, selection(r), self.work)
        self.write('changed', base)
        self.assertRaises(ValueError, verify, r, selection(r), self.work)

    @unittest.skipUnless(Draft202012Validator, 'jsonschema is needed by the command')
    def test_reader_cli(self):
        tb = SAMPLES / 'tb'
        good = tb / 'report.en.json'
        args = [sys.executable, ROOT / 'tools/verify_report.py', '--root', SAMPLES,
                '--selected', tb / 'selected.json']
        def check(path, code):
            result = subprocess.run([*args, path], capture_output=True, text=True, timeout=15)
            self.assertEqual(result.returncode, code, result.stderr)
            if code:
                self.assertEqual(result.stdout, '')
                self.assertNotIn('Traceback', result.stderr)
            else:
                self.assertEqual(json.loads(result.stdout)['gate'], 'fail')
        check(good, 0)
        for bad in ['{"a":0,"a":1}', '{', 'NaN', '{}',
                    good.read_text().replace('kirima-lint.report/1', 'kirima-lint.report/99'),
                    good.read_text().replace('"endLine": 3', '"endLine": 0')]:
            check(self.work / self.write(bad), 2)


if __name__ == '__main__':
    unittest.main()
