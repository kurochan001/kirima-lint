# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Coverage accounting and instance weights, independent of the report writer."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

DEFAULT, WEIGHT = 'KL-COV-007', 'KL-COV-008'
GROUP = """module demo(input logic [3:0] code, input logic valid);
  localparam int ZERO = 0;
  covergroup transfers;
    cp: coverpoint code iff (valid) { bins full = {15}; EXTRA }
    flag: coverpoint valid;
    pair: cross cp, flag;
  endgroup
endmodule
"""


class TemplateCoverageTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', DEFAULT, '--check', WEIGHT, path)
        self.assertCountEqual(ids(report), list(expected))
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 1)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_explicit_default(self):
        for array in ('', '[]'):
            src = GROUP.replace('EXTRA', f'bins other{array} = default;')
            (site, evidence), = self.inspect(src, DEFAULT)
            self.assertEqual(site, 'default')
            self.assertEqual(evidence, dict(coverpoint='cp', bin='other', array=bool(array)))

    def test_exclusions(self):
        for extra in ('bins other = {[0:14]};', 'illegal_bins other = default;',
                      'option.weight = 1;', 'type_option.weight = 0;'):
            with self.subTest(extra=extra):
                self.inspect(GROUP.replace('EXTRA', extra))
        self.inspect(GROUP.replace('EXTRA', '').replace('covergroup transfers;',
                                                        'covergroup transfers; option.weight = 0;'))

    def test_weighted_items(self):
        (site, evidence), = self.inspect(GROUP.replace('EXTRA', 'option.weight = ZERO;'), WEIGHT)
        self.assertEqual(site, 'ZERO')
        self.assertEqual(evidence, dict(kind='coverpoint', name='cp', weight=0))
        src = GROUP.replace('EXTRA', '').replace('cp, flag;', 'cp, flag { option.weight = 0; }')
        (site, evidence), = self.inspect(src, WEIGHT)
        self.assertEqual(site, '0')
        self.assertEqual(evidence, dict(kind='cross', name='pair', weight=0))

    def test_orthogonal_advice(self):
        src = GROUP.replace('EXTRA', 'bins other = default; option.weight = 0;')
        self.inspect(src, DEFAULT, WEIGHT)
        for rule in (DEFAULT, WEIGHT):
            self.assertEqual(ids(self.check(0, '--profile', 'tb', '--check', rule, self.write(src))),
                             [rule])


if __name__ == '__main__':
    unittest.main()
