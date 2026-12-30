# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import json
from pathlib import Path
import subprocess
import sys
import unittest

from harness import CASES, CLI, ROOT, CliTestCase, Draft202012Validator
from test_editor import SAMPLES, digest
from test_saved import selection


@unittest.skipUnless(Draft202012Validator, 'review requires jsonschema')
class ReviewTest(CliTestCase):
    def run_project(self, folder, source, profile='tb', flags=(), extra=''):
        work = self.work / folder
        work.mkdir(exist_ok=True)
        (work / 'input.sv').write_text(source)
        (work / 'lint.toml').write_text(
            f'version = 1\nprofile = "{profile}"\nsources = ["input.sv"]\n'
            'defines = ["PRIVATE_SETTING=1"]\n' + extra)
        p = subprocess.run([CLI, '--config', 'lint.toml', '--format', 'json', *flags],
                           cwd=work, capture_output=True, timeout=15)
        self.assertIn(p.returncode, (0, 1), p)
        report = json.loads(p.stdout)
        selected = dict(selection(report), setupFiles=report['setupFiles'],
                        exitCode=p.returncode, reportSha256=digest(p.stdout))
        (work / 'report.json').write_bytes(p.stdout)
        (work / 'selected.json').write_text(json.dumps(selected))
        return report

    def review(self, folder, lang='en', *, code=0, index=1, after=None):
        args = [sys.executable, ROOT / 'tools/review_report.py', '--root', folder, '--lang', lang,
                '--finding', str(index), '--selected', Path(folder) / 'selected.json',
                Path(folder) / 'report.json']
        if after:
            args += ['--after-run', after, '--after-root', after]
        p = subprocess.run(args, cwd=self.work, capture_output=True, text=True, timeout=15)
        self.assertEqual(p.returncode, code, p)
        if code:
            self.assertEqual(p.stdout, '')
            self.assertNotIn('Traceback', p.stderr)
            return None
        self.assertNotIn('PRIVATE_SETTING', p.stdout)
        self.assertNotIn('private comment', p.stdout)
        self.assertNotIn('reviewer', p.stdout)
        self.assertNotIn('replacement', p.stdout)
        return json.loads(p.stdout)

    def test_prototypes(self):
        for name in ['shift', 'compare', 'shadow', 'stimulus']:
            src = '// private comment\n' + (CASES / (name + '.sv')).read_text()
            r = self.run_project(name, src, profile='rtl' if name == 'shift' else 'tb')
            en = self.review(name)
            ja = self.review(name, 'ja')
            self.assertEqual(en['schema'], 'kirima-lint.review/1')
            self.assertEqual(en['finding'], ja['finding'])
            self.assertEqual(en['gate'], r['gate'])
            self.assertEqual(en['finding']['ruleId'], r['findings'][0]['ruleId'])
            self.assertEqual(en['review']['mode'], 'confirm-intent')
            self.assertNotEqual(en['review']['question'], ja['review']['question'])
            self.assertTrue(en['review']['checks'])
            self.assertTrue(en['review']['choices'])
            self.assertEqual((self.work / name / 'input.sv').read_text(), src)

    def test_hold_back(self):
        macro = ('`define TEST if (a != b) $error;\n'
                 'module m; logic a,b; initial `TEST endmodule')
        self.run_project('macro', macro)
        self.assertEqual(self.review('macro')['review']['reason'], 'unmapped-location')
        self.run_project('unknown', (CASES / 'shift.sv').read_text())
        self.assertEqual(self.review('unknown')['review']['reason'], 'unsupported-rule')
        self.review('macro', code=2, index=0)
        self.review('macro', code=2, index=2)
        (self.work / 'macro/input.sv').write_text('changed')
        self.review('macro', code=2)

    def test_different_edits_can_all_pass(self):
        src = '\ufeff// 🐈\n' + (SAMPLES / 'tb/check.sv').read_text()
        r = self.run_project('before', src)
        f, = r['findings']
        cases = [(remedy['id'], src.replace(remedy['original'], remedy['replacement']))
                 for remedy in f['remedies']]
        cases.extend([('two-state', src.replace('input logic', 'input bit')),
                      ('disabled', src.replace('got != exp', "1'b0"))])
        for label, edited in cases:
            with self.subTest(label=label):
                post = self.run_project(label, edited)
                self.assertEqual(post['gate'], 'pass')
                diff = self.review('before', after=label)['comparison']
                self.assertEqual(diff['change'], label if label.endswith('-unknown') else 'other-edit')
                self.assertFalse(diff['behaviorVerified'])

    def test_policy_only(self):
        src = (CASES / 'compare.sv').read_text()
        r = self.run_project('before', src)
        f, = r['findings']
        policy = dict(schema='kirima-lint.baseline/1', entries=[
            dict(ruleId=f['ruleId'], fingerprint=f['fingerprint'])])
        # Put the policy under the verified workspace.
        work = self.work / 'after'
        work.mkdir(exist_ok=True)
        (work / 'known.json').write_text(json.dumps(policy))
        post = self.run_project('after', src, flags=('--baseline', 'known.json'))
        self.assertEqual(post['gate'], 'pass')
        self.assertEqual(self.review('after')['review']['reason'], 'known-debt')
        diff = self.review('before', after='after')['comparison']
        self.assertEqual(diff['change'], 'policy-changed')
        self.run_project('changed', src, profile='rtl')
        self.assertEqual(self.review('before', after='changed')['comparison']['change'],
                         'configuration-changed')


if __name__ == '__main__':
    unittest.main()
