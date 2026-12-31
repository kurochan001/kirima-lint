# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the UVM rules' documented examples without an external library."""
import json
import unittest
from xml.etree import ElementTree

from harness import CliTestCase, ROOT, ids
from test_pitfall_guides import GUIDES, examples

CONFIG = ROOT / 'examples' / 'tb-kirima-uvm.toml'
RULES = [f'KL-UVM-{i:03}' for i in range(10, 22)]


class KirimaGuidesTest(CliTestCase):
    def test_examples_and_controls(self):
        for rule in RULES:
            with self.subTest(rule=rule):
                doc = (GUIDES / f'{rule}.md').read_text(encoding='utf-8')
                ElementTree.parse(GUIDES / 'figures' / f'{rule}.svg')
                source, control = examples(doc)
                path = self.write(source)
                original = self.check(0, '--profile', 'tb', path)
                self.assertEqual(ids(original), [])
                args = ('--config', CONFIG, path)
                result = self.check(0, *args)
                self.assertCountEqual(result['configuration']['optionalChecks'], RULES)
                self.assertEqual(ids(result), [rule])
                finding, = result['findings']
                loc = finding['location']
                self.assertIn(f"{loc['line']} 行 {loc['column']} 列", doc)
                self.assertIn(f"`{finding['severity']}`、終了値 `0`", doc)
                for key, value in finding['evidence'].items():
                    self.assertIn(f'| `{key}` | `{json.dumps(value, ensure_ascii=False)}` |', doc)
                ja = self.check(0, '--profile', 'tb', '--check', rule, '--lang', 'ja', path)
                other, = ja['findings']
                self.assertNotEqual(finding['message'], other['message'])
                for field in ('ruleId', 'location', 'severity', 'evidence'):
                    self.assertEqual(finding[field], other[field])
                sarif = self.invoke(*args, '--format', 'sarif')
                self.assertEqual(sarif.returncode, 0)
                item, = json.loads(sarif.stdout)['runs'][0]['results']
                self.assertEqual(item['ruleId'], rule)
                self.assertEqual(item['level'], 'note')
                self.assertEqual(ids(self.check(0, '--config', CONFIG, self.write(control))), [])

    def test_profile_boundaries(self):
        path = self.write('module m; endmodule')
        for rule in RULES:
            with self.subTest(rule=rule):
                self.check(2, '--profile', 'rtl', '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
