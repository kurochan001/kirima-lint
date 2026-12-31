# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the SVA examples and controls with the documented opt-in settings."""
import json
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids
from test_pitfall_guides import GUIDES, examples

CONFIG = ROOT / 'examples' / 'sva-formal.toml'
RULES = [f'KL-SVA-{i:03}' for i in range(5, 13)]


class SvaGuidesTest(CliTestCase):
    def test_examples_and_controls(self):
        for rule in RULES:
            with self.subTest(rule=rule):
                doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                source, control = examples(doc)
                path = self.write(source)
                self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
                args = ('--config', CONFIG)
                if rule == 'KL-SVA-012':
                    self.assertEqual(ids(self.check(0, *args, path)), [])
                    args += ('--check', rule)
                result = self.check(0, *args, path)
                expected = RULES if rule == 'KL-SVA-012' else RULES[:-1]
                self.assertCountEqual(result['configuration']['optionalChecks'], expected)
                self.assertEqual(ids(result), [rule])
                finding, = result['findings']
                loc = finding['location']
                self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                self.assertIn(f"`{finding['severity']}`、終了値 `0`", doc)
                doc = doc.replace(r'\|', '|')
                for key, value in finding['evidence'].items():
                    self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)
                ja = self.check(0, '--profile', 'tb', '--check', rule, '--lang', 'ja', path)
                other, = ja['findings']
                self.assertNotEqual(finding['message'], other['message'])
                for field in ('ruleId', 'location', 'severity', 'evidence'):
                    self.assertEqual(finding[field], other[field])
                sarif = self.invoke(*args, path, '--format', 'sarif')
                self.assertEqual(sarif.returncode, 0)
                item, = json.loads(sarif.stdout)['runs'][0]['results']
                self.assertEqual(item['ruleId'], rule)
                self.assertEqual(item['level'], 'note')
                self.assertEqual(ids(self.check(0, *args, self.write(control))), [])

    def test_profile_boundaries(self):
        path = self.write('module m; endmodule')
        for rule in RULES:
            with self.subTest(rule=rule):
                self.check(2, '--profile', 'rtl', '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
