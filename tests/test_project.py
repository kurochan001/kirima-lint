# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Project-wide editor workflow. All source changes happen in a private copy."""
from copy import deepcopy
import json
import shutil
import subprocess
import sys
import unittest

from harness import ROOT, CliTestCase, Draft202012Validator
from test_editor import SAMPLES, digest
from test_saved import read_json, verify


PROJECT = SAMPLES / 'project'
ARGS = ('--config', 'lint.toml', '--baseline', 'baseline.json', '--waivers', 'waivers.json')


class ProjectTest(CliTestCase):
    def setUp(self):
        super().setUp()
        shutil.copytree(PROJECT, self.work, dirs_exist_ok=True)

    def test_project_reports(self):
        views = []
        for lang in ('ja', 'en'):
            saved = self.work / lang
            selected = read_json(saved / 'selected.json')
            report = self.check(1, *ARGS, '--lang', lang)
            self.assertEqual(report, read_json(saved / 'report.json'))
            self.assertEqual(selected['reportSha256'], digest((saved / 'report.json').read_bytes()))
            view = verify(report, selected, self.work)
            views.append(view)
            self.assertEqual(view['gate'], 'fail')
            debt, new, waived = view['findings']
            self.assertEqual([v['status'] for v in view['findings']], ['known-debt', 'new', 'waived'])
            self.assertEqual(debt['location']['path'], 'rtl/check.sv')
            self.assertEqual(debt['relatedLocations'][-1],
                             dict(path='rtl/sample.svh', start=dict(line=0, character=20),
                                  end=dict(line=0, character=26)))
            self.assertEqual(new['location'], dict(path='tb/check.sv', start=dict(line=5, character=20),
                                                    end=dict(line=5, character=30)))
            self.assertEqual(new['availableRemedies'], ['reject-unknown', 'match-unknown'])
            self.assertEqual(debt['availableRemedies'], [])
            self.assertEqual(waived['availableRemedies'], [])
        self.assertEqual(views[0], views[1])

    def test_wrong_role_invalidates_view(self):
        report = read_json(self.work / 'ja/report.json')
        selected = read_json(self.work / 'ja/selected.json')
        for role in ('rtl', 'shared', 'external', None):
            wrong = deepcopy(report)
            wrong['findings'][1]['role'] = role
            self.assertRaises(ValueError, verify, wrong, selected, self.work)

    def reader(self, code, *options):
        proc = subprocess.run([sys.executable, ROOT / 'tools/verify_report.py', '--root', '.',
                               '--selected', 'ja/selected.json', *options, 'ja/report.json'],
                              cwd=self.work, capture_output=True, text=True, timeout=15)
        self.assertEqual(proc.returncode, code, proc.stderr)
        if code:
            self.assertNotIn('Traceback', proc.stderr)
            self.assertEqual(proc.stdout, '')
            return None
        return json.loads(proc.stdout)

    @unittest.skipUnless(Draft202012Validator, 'the reader requires jsonschema')
    def test_preview_then_rerun(self):
        path = self.work / 'tb/check.sv'
        raw = path.read_bytes()
        for choice in ('reject-unknown', 'match-unknown'):
            with self.subTest(choice=choice):
                view = self.reader(0, '--finding', '2', '--preview', choice)
                self.assertEqual(path.read_bytes(), raw)
                self.assertEqual(view['inputSha256'], digest(raw))
                self.assertEqual(view['location']['path'], 'tb/check.sv')
                remedy = view['remedy']
                self.assertEqual(remedy['id'], choice)
                self.assertEqual(remedy['original'], 'got != exp')
                self.assertIn('X/Z', remedy['intent'])
                # Simulate accepting the preview only in this test's temporary workspace.
                path.write_bytes(raw.replace(remedy['original'].encode(),
                                             remedy['replacement'].encode(), 1))
                self.reader(2, '--finding', '2', '--preview', choice)
                result = self.check(0, *ARGS)
                self.assertEqual(result['configSha256'], view['configSha256'])
                self.assertFalse(result['clean'])
                self.assertEqual([f['status'] for f in result['findings']], ['known-debt', 'waived'])
                path.write_bytes(raw)

    @unittest.skipUnless(Draft202012Validator, 'the reader requires jsonschema')
    def test_unavailable_or_stale(self):
        for number in (0, 1, 3, 4, -1):
            self.reader(2, '--finding', str(number), '--preview', 'reject-unknown')
        self.reader(2, '--finding', '2')
        self.reader(2, '--preview', 'match-unknown')
        self.write('logic signed [7:0] sample;\n', 'rtl/sample.svh')
        self.reader(2, '--finding', '2', '--preview', 'match-unknown')


if __name__ == '__main__':
    unittest.main()
