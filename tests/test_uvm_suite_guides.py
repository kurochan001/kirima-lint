# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the documented examples and controls of the kirimasim-uvm-tests rules."""
import json
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids
from test_pitfall_guides import GUIDES, examples

CONFIG = ROOT / 'examples' / 'tb-uvm-suite.toml'
RULES = ['KL-TB-054'] + [f'KL-UVM-{i:03}' for i in range(25, 31)]
WARNINGS = {'KL-TB-054'}


class UvmSuiteGuidesTest(CliTestCase):
    def test_examples_and_controls(self):
        for rule in RULES:
            with self.subTest(rule=rule):
                doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                source, control = examples(doc)
                path = self.write(source)
                self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
                code = int(rule in WARNINGS)
                args = ('--config', CONFIG, path)
                result = self.check(code, *args)
                self.assertCountEqual(result['configuration']['optionalChecks'], RULES)
                self.assertEqual(ids(result), [rule])
                finding, = result['findings']
                loc = finding['location']
                self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                self.assertIn(f"`{finding['severity']}`、終了値 `{code}`", doc)
                for key, value in finding['evidence'].items():
                    self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)
                ja = self.check(code, '--profile', 'tb', '--check', rule, '--lang', 'ja', path)
                other, = ja['findings']
                self.assertNotEqual(finding['message'], other['message'])
                for field in ('ruleId', 'location', 'severity', 'evidence'):
                    self.assertEqual(finding[field], other[field])
                sarif = self.invoke(*args, '--format', 'sarif')
                self.assertEqual(sarif.returncode, code)
                item, = json.loads(sarif.stdout)['runs'][0]['results']
                self.assertEqual(item['ruleId'], rule)
                self.assertEqual(item['level'], 'warning' if code else 'note')
                self.assertEqual(ids(self.check(0, '--config', CONFIG, self.write(control))), [])

    def test_mixed_checks_by_role(self):
        for rule in RULES:
            with self.subTest(rule=rule):
                source, _ = examples((GUIDES / f'{rule}.md').read_text(encoding='utf-8'))
                paths = [self.write(source.replace('demo', 'm_' + role).replace(
                    'uvm_pkg', 'uvm_pkg' if role == 'tb' else f'p_{role}'), f'{role}/check.sv')
                    for role in ('rtl', 'tb', 'shared')]
                report = self.check(int(rule in WARNINGS), '--profile', 'mixed', '--rtl-dir',
                                    'rtl', '--tb-dir', 'tb', '--shared-dir', 'shared',
                                    '--check', rule, *paths)
                self.assertEqual(ids(report), [rule])
                self.assertEqual(report['findings'][0]['role'], 'tb')

    def test_profile_boundaries(self):
        path = self.write('module m; endmodule')
        for rule in RULES:
            with self.subTest(rule=rule):
                self.check(2, '--profile', 'rtl', '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
