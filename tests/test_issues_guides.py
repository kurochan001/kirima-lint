# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the examples and controls in the illustrated reference with the sample TOML."""
import json
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids
from test_pitfall_guides import GUIDES, examples

CHECKS = {
    'rtl-issues': ['KL-RTL-064', 'KL-RTL-065'],
    'tb-issues': ['KL-TB-041', 'KL-TB-042', 'KL-TB-043', 'KL-TB-044', 'KL-TB-045', 'KL-TB-046',
                  'KL-RAND-007', 'KL-RAND-008', 'KL-RAND-009', 'KL-RAND-010', 'KL-COV-013',
                  'KL-SVA-022', 'KL-SVA-023'],
}


class IssuesGuidesTest(CliTestCase):
    def test_examples_and_controls(self):
        for example_name, rules in CHECKS.items():
            profile = example_name.split('-')[0]
            config = ROOT / 'examples' / f'{example_name}.toml'
            for rule in rules:
                with self.subTest(rule=rule):
                    doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                    ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                    example, control = examples(doc)
                    args = ('--config', config, self.write(example))
                    self.assertEqual(ids(self.check(0, '--profile', profile, args[-1])), [])
                    report = self.check(0, *args)
                    self.assertCountEqual(report['configuration']['optionalChecks'], rules)
                    self.assertEqual(ids(report), [rule])
                    finding, = report['findings']
                    loc = finding['location']
                    self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                    self.assertIn(f"`{finding['severity']}`、終了値 `0`", doc)
                    for key, value in finding['evidence'].items():
                        self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)

                    solo = self.check(0, '--profile', profile, '--check', rule,
                                      '--lang', 'ja', args[-1])
                    self.assertEqual(ids(solo), [rule])
                    other, = solo['findings']
                    self.assertNotEqual(finding['message'], other['message'])
                    for field in ('location', 'evidence', 'severity'):
                        self.assertEqual(finding[field], other[field])

                    sarif = self.invoke(*args, '--format', 'sarif')
                    self.assertEqual(sarif.returncode, 0)
                    item, = json.loads(sarif.stdout)['runs'][0]['results']
                    self.assertEqual(item['ruleId'], rule)
                    self.assertEqual(item['level'], 'note')
                    self.assertEqual(ids(self.check(0, '--config', config, self.write(control))), [])

    def test_mixed_checks_by_role(self):
        for example_name, rules in CHECKS.items():
            profile = example_name.split('-')[0]
            for rule in rules:
                with self.subTest(rule=rule):
                    doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                    source, _ = examples(doc)
                    paths = [self.write(source.replace('demo', 'm_' + role),
                                        f'{role}/check.sv') for role in ('rtl', 'tb', 'shared')]
                    report = self.check(0, '--profile', 'mixed', '--rtl-dir', 'rtl', '--tb-dir',
                                        'tb', '--shared-dir', 'shared', '--check', rule, *paths)
                    self.assertEqual(ids(report), [rule])
                    self.assertEqual(report['findings'][0]['role'], profile)

    def test_profile_boundaries(self):
        path = self.write('module m; endmodule')
        for example_name, rules in CHECKS.items():
            profile = example_name.split('-')[0]
            wrong = 'tb' if profile == 'rtl' else 'rtl'
            for rule in rules:
                with self.subTest(rule=rule):
                    self.check(2, '--profile', wrong, '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
