# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import json
from pathlib import Path
import subprocess
import sys
import unittest

from harness import CLI, ROOT, CliTestCase, Draft202012Validator
from test_editor import SAMPLES, digest


@unittest.skipUnless(Draft202012Validator, 'the lint gate requires jsonschema')
class GateTest(CliTestCase):
    def setUp(self):
        super().setUp()
        self.config = self.write('version = 1\nprofile = "tb"\nsources = ["input.sv"]\n', 'lint.toml')
        self.src = self.write((SAMPLES / 'tb/check.sv').read_text())

    def gate(self, code, *args):
        result = subprocess.run([sys.executable, ROOT / 'tools/lint_gate.py', *args],
                                cwd=self.work, capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, code, result)
        self.assertNotIn('Traceback', result.stderr)
        obj = json.loads(result.stdout)
        self.assertEqual(list(obj), ['lint'])
        lint = obj['lint']
        self.assertEqual(lint['exitCode'], code)
        self.assertEqual(lint['gate'], ['pass', 'fail', 'incomplete', 'incomplete'][code])
        self.assertEqual(lint['complete'], code < 2)
        if code > 1:
            self.assertFalse(lint['clean'])
        return lint

    def launch(self, code, *flags, out='run'):
        return self.gate(code, 'run', '--root', '.', '--config', self.config,
                         '--cli', CLI, '--out', out, *flags)

    def saved(self, code, out='run', selected=None):
        return self.gate(code, 'check', '--root', '.', '--selected',
                         selected or Path(out) / 'selected.json', Path(out) / 'report.json')

    def test_unapplied_parameter_cannot_pass_or_export_a_baseline(self):
        self.write('module top #(parameter int SIZE=4)(); endmodule')
        self.write('version=1\nsources=["input.sv"]\nparameters=["SISE=8"]\n', self.config)
        self.launch(2)
        self.assertFalse((self.work / 'run/selected.json').exists())
        p = self.invoke('--config', self.config, '--format', 'baseline')
        self.assertEqual(p.returncode, 2)
        r = json.loads(p.stdout)
        self.assertEqual(r['gate'], 'incomplete')
        self.assertNotIn('entries', r)
        self.assertEqual(r['findings'][0]['ruleId'], 'KL-ELAB')

    def test_gate_include_shadowing(self):
        self.write('`include "defs.svh"\nmodule m; endmodule\n')
        self.write('// library header\n', 'lib/defs.svh')
        self.write('version=1\nsources=["input.sv"]\nincludeDirs=["lib"]\n', self.config)
        original = self.launch(0)
        self.assertEqual(self.saved(0), original)
        self.write('broken header\n', 'defs.svh')
        self.saved(2)
        self.launch(2, out='fresh')

    def test_gate_source_alias(self):
        link = self.work / 'alias.sv'
        link.symlink_to(self.src)
        self.write('version=1\nprofile="tb"\nsources=["alias.sv"]\n', self.config)
        result = self.launch(1)
        self.assertEqual(result, self.saved(1))
        link.unlink()
        link.symlink_to(self.write((self.work / self.src).read_text(), 'copy.sv'))
        self.saved(2)
        other = self.launch(1, out='after')
        self.assertNotEqual(result['configSha256'], other['configSha256'])

    def test_failure_and_clean(self):
        result = self.launch(1)
        self.assertEqual(result['statuses'], {'new': 1})
        self.assertEqual(self.saved(1), result)
        self.assertEqual(result['reportSha256'], digest((self.work/'run/report.json').read_bytes()))
        self.write('module t; endmodule')
        self.saved(2)
        clean = self.launch(0, out='rerun')
        self.assertTrue(clean['clean'])
        self.assertEqual(self.saved(0, out='rerun'), clean)
        self.saved(2, out='rerun', selected='run/selected.json')

    def test_no_overwrite_and_report_tampering(self):
        result = self.launch(1)
        self.launch(2)
        self.assertEqual(self.saved(1), result)
        report = self.work / 'run/report.json'
        original = report.read_text()
        for value in [original.replace('got != exp', 'a != b'), original+'\n', '{}', '{']:
            report.write_text(value)
            self.saved(2)
        report.write_text(original)
        selected = self.work / 'run/selected.json'
        selected.write_text(json.dumps(dict(json.loads(selected.read_bytes()), exitCode=0)))
        self.saved(2)

    def test_incomplete(self):
        self.write('module broken(; endmodule')
        self.launch(2)
        self.assertFalse((self.work / 'run/selected.json').exists())
        self.assertTrue((self.work / 'run/report.json').exists())
        self.write('module a; endmodule')
        self.write('version=1\nsources=["input.sv"]\ntidy=["NoSuchCheck"]', self.config)
        self.launch(3, out='bad')
        self.assertFalse((self.work / 'bad/selected.json').exists())

    def test_source_in_another_encoding(self):
        # slang warns about the encoding. Keep the gate usable for both outcomes.
        code = ('module t; logic a, b;\n'
                '  initial /* 比較 */ if (a != b) $error;\n'
                '  initial if (a != b) $error; // ﾃｱ\n'
                'endmodule\n')
        (self.work / self.src).write_bytes(code.encode('cp932'))
        result = self.launch(1)
        self.assertEqual(self.saved(1), result)
        (self.work / self.src).write_bytes(code.replace('!=', '!==').encode('cp932'))
        self.saved(2)
        base = self.write(self.invoke('--config', self.config, '--format', 'baseline').stdout,
                          'baseline.json')
        accepted = self.launch(0, '--baseline', base, out='accepted')
        self.assertEqual(set(accepted['statuses']), {'known-debt'})
        self.assertEqual(self.saved(0, out='accepted'), accepted)

    def test_policy(self):
        baseline = self.invoke('--config', self.config, '--format', 'baseline').stdout
        base = self.write(baseline, 'baseline.json')
        debt = self.launch(0, '--baseline', base)
        self.assertEqual(debt, self.saved(0))
        self.assertFalse(debt['clean'])
        self.assertEqual(debt['statuses'], {'known-debt': 1})
        entry, = json.loads(baseline)['entries']
        item = dict(entry, expires='9999-01-01', reviewer='team', reason='control')
        raw = json.dumps({'schema': 'kirima-lint.waivers/1', 'entries': [item]})
        policy = self.write(raw, 'waivers.json')
        waived = self.launch(0, '--waivers', policy, out='waived')
        self.assertEqual(waived, self.saved(0, out='waived'))
        self.assertEqual(waived['statuses'], {'waived': 1})
        self.write(raw+' ', policy)
        self.saved(2, out='waived')

    def test_setup_change_and_missing_cli(self):
        self.launch(1)
        self.write('version=1\n', self.config)
        self.saved(2)
        self.gate(3, 'run', '--root', '.', '--config', self.config,
                  '--cli', 'no-such-executable', '--out', 'bad')


if __name__ == '__main__':
    unittest.main()
