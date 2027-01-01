# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check the handbook profiles, diagnostics, guide examples and mixed-file roles."""
import json
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids
from test_pitfall_guides import GUIDES, examples

CONFIGS = {
    'rtl-handbook': ['KL-RTL-058', 'KL-RTL-059', 'KL-RTL-060', 'KL-RTL-061', 'KL-RTL-062'],
    'tb-handbook': ['KL-TB-031', 'KL-TB-032', 'KL-COV-012'],
    'tb-verilator': ['KL-SVA-019'],
    'tb-yosys': ['KL-SVA-020'],
}


class HandbookGuidesTest(CliTestCase):
    def test_examples(self):
        for name, checks in CONFIGS.items():
            profile = name.split('-')[0]
            config = ROOT / 'examples' / f'{name}.toml'
            for rule in checks:
                with self.subTest(rule=rule):
                    doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                    ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                    example, control = examples(doc)
                    path = self.write(example)
                    self.assertEqual(ids(self.check(0, '--profile', profile, path)), [])
                    args = ('--config', config, path)
                    report = self.check(0, *args)
                    self.assertCountEqual(report['configuration']['optionalChecks'], checks)
                    self.assertEqual(ids(report), [rule])
                    finding, = report['findings']
                    self.assertEqual(finding['severity'], 'advice')
                    loc = finding['location']
                    self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                    for key, value in finding['evidence'].items():
                        self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)
                    selected = ('--profile', profile, '--check', rule, '--lang', 'ja')
                    other, = self.check(0, *selected, path)['findings']
                    self.assertNotEqual(other['message'], finding['message'])
                    for key in ('location', 'ruleId', 'severity', 'evidence'):
                        self.assertEqual(other[key], finding[key])
                    sarif = self.invoke(*args, '--format', 'sarif')
                    self.assertEqual(sarif.returncode, 0)
                    item, = json.loads(sarif.stdout)['runs'][0]['results']
                    self.assertEqual((item['ruleId'], item['level']), (rule, 'note'))
                    self.assertEqual(ids(self.check(0, '--config', config, self.write(control))), [])

    def test_roles(self):
        for name, checks in CONFIGS.items():
            profile = name.split('-')[0]
            for rule in checks:
                with self.subTest(rule=rule):
                    example, _ = examples((GUIDES / f'{rule}.md').read_text(encoding='utf-8'))
                    wrong = 'tb' if profile == 'rtl' else 'rtl'
                    self.check(2, '--profile', wrong, '--check', rule, self.write(example))
                    files = []
                    for role in ('rtl', 'tb', 'shared'):
                        text = example.replace('demo', 'm_' + role)
                        for child in ('model(', 'fifo('):
                            text = text.replace('module ' + child, f'module {role}_{child}')
                        text = text.replace('  model dut', f'  {role}_model dut')
                        text = text.replace('  fifo u_fifo', f'  {role}_fifo u_fifo')
                        files.append(self.write(text, f'{role}/test.sv'))
                    report = self.check(0, '--profile', 'mixed', '--rtl-dir', 'rtl',
                                        '--tb-dir', 'tb', '--shared-dir', 'shared',
                                        '--check', rule, *files)
                    self.assertEqual(ids(report), [rule])
                    self.assertEqual(report['findings'][0]['role'], profile)


if __name__ == '__main__':
    unittest.main()
