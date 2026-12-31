# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check ASCII case collisions among potential kirimasim-ams bridge pins."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-AMS-001'
SOURCE = """module demo;
  reg Sense, sENSe;
  initial $display("%b %b", Sense, sENSe);
endmodule
"""


class SeriesAmsTest(CliTestCase):
    def inspect(self, text):
        path = self.write(text)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        return self.check(0, '--profile', 'tb', '--check', RULE, path)

    def test_bridge_candidates(self):
        for text in (SOURCE, 'module demo(input wire Sense, output logic sENSe); '
                             'always_comb sENSe = Sense; endmodule'):
            with self.subTest(source=text):
                f, = self.inspect(text)['findings']
                self.assertEqual(f['ruleId'], RULE)
                self.assertEqual(f['severity'], 'advice')
                self.assertEqual(f['evidence'], dict(name='sENSe', lookupKey='sense',
                                                     otherName='Sense'))
                self.assertEqual(span(text.encode(), f['location']), 'sENSe')
                self.assertEqual(len(f['relatedLocations']), 1)

    def test_escaped_pin_uses_full_token(self):
        text = r'module demo; reg \Sense+ , \sENSe+ ; endmodule'
        f, = self.inspect(text)['findings']
        self.assertEqual(f['ruleId'], RULE)
        self.assertEqual(f['evidence']['lookupKey'], 'sense+')
        self.assertEqual(span(text.encode(), f['location']), r'\sENSe+')
        other, = f['relatedLocations']
        self.assertEqual(span(text.encode(), other), r'\Sense+')

    def test_unrelated_names_types_and_scopes(self):
        for text in (SOURCE.replace('sENSe', 'sense_1'),
                     SOURCE.replace('reg Sense,', 'reg Sense; reg [1:0]'),
                     SOURCE.replace('reg Sense,', 'reg Sense; real').replace('%b %b', '%b %f'),
                     'module a; logic Sense; endmodule module b; logic sense; endmodule',
                     'module a; task automatic t; bit Sense, sense; endtask endmodule'):
            with self.subTest(source=text):
                self.assertEqual(ids(self.inspect(text)), [])


if __name__ == '__main__':
    unittest.main()
