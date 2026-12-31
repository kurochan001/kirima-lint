# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the examples and controls in the illustrated reference with the sample TOML."""
import json
import re
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids

GUIDES = ROOT / 'docs/rules/guide'
CHECKS = {
    'rtl': ('KL-RTL-031', 'KL-RTL-032'),
    'tb': ('KL-TB-010', 'KL-TB-011', 'KL-TB-012', 'KL-RAND-003', 'KL-RAND-004',
           'KL-SVA-003', 'KL-SVA-004', 'KL-COV-002', 'KL-COV-003'),
}
WARNINGS = {'KL-RTL-032', 'KL-TB-010', 'KL-TB-012', 'KL-SVA-004'}


def examples(text):
    source = re.search(r'```systemverilog\n(.*?)```', text, re.S)[1]
    patch = re.search(r'```diff\n(.*?)```', text, re.S)[1]
    # Each guide has a single unified diff hunk with context.
    hunk = patch.splitlines(keepends=True)[1:]
    old = ''.join(line[1:] for line in hunk if line[0] in ' -')
    new = ''.join(line[1:] for line in hunk if line[0] in ' +')
    if source.count(old) != 1 or new == old:
        raise ValueError('control does not match example')
    return source, source.replace(old, new)


class PitfallGuidesTest(CliTestCase):
    def test_examples_and_controls(self):
        for profile, rules in CHECKS.items():
            config = ROOT / 'examples' / f'{profile}-pitfalls.toml'
            for rule in rules:
                with self.subTest(rule=rule):
                    doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                    ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                    example, control = examples(doc)
                    code = int(rule in WARNINGS)
                    args = ('--config', config, self.write(example))
                    report = self.check(code, *args)
                    self.assertCountEqual(report['configuration']['optionalChecks'], rules)
                    self.assertEqual(ids(report), [rule])
                    finding, = report['findings']
                    loc = finding['location']
                    self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                    self.assertIn(f"`{finding['severity']}`、終了値 `{code}`", doc)
                    for key, value in finding['evidence'].items():
                        self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)

                    solo = self.check(code, '--profile', profile, '--check', rule,
                                      '--lang', 'ja', args[-1])
                    self.assertEqual(ids(solo), [rule])
                    other, = solo['findings']
                    self.assertNotEqual(finding['message'], other['message'])
                    for field in ('location', 'evidence', 'severity'):
                        self.assertEqual(finding[field], other[field])

                    sarif = self.invoke(*args, '--format', 'sarif')
                    self.assertEqual(sarif.returncode, code)
                    item, = json.loads(sarif.stdout)['runs'][0]['results']
                    self.assertEqual(item['ruleId'], rule)
                    self.assertEqual(item['level'], 'warning' if code else 'note')
                    self.assertEqual(ids(self.check(0, '--config', config, self.write(control))), [])

    def test_profile_boundaries(self):
        path = self.write('module m; endmodule')
        for profile, rules in CHECKS.items():
            wrong = 'tb' if profile == 'rtl' else 'rtl'
            for rule in rules:
                with self.subTest(rule=rule):
                    self.check(2, '--profile', wrong, '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
