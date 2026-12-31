# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Scope the kirimasim 0.7.4 DPI compatibility check to a fixed-array slice."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-TB-018'
PROBE = """module demo;
  import "DPI-C" function int probe(input int size, input byte data[]);
  byte values[4];
  initial $display("%d", probe(3, values[0:2]));
endmodule
"""


class TemplateDpiTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', RULE, path)
        self.assertEqual(ids(report), list(expected))
        if expected:
            f, = report['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 1)
            self.assertIn('0.7.4', f['message'])
            self.assertEqual(span(src.encode(), f['location']), 'values[0:2]')
            self.assertEqual(f['evidence'], dict(target='kirimasim 0.7.4', subroutine='probe',
                                                  formal='data', argument=2))

    def test_dpi_and_names(self):
        self.inspect(PROBE, RULE)
        self.inspect(PROBE.replace('probe(3, values[0:2])',
                                   'probe(.data(values[0:2]), .size(3))'), RULE)

    def test_whole_arrays_and_sv(self):
        for dim in ('[4]', '[]', '[$]'):
            with self.subTest(dim=dim):
                self.inspect(PROBE.replace('values[4]', 'values' + dim)
                             .replace('values[0:2]', 'values'))
        self.inspect(PROBE.replace('import "DPI-C" function', 'function automatic')
                     .replace('data[]);', 'data[]); return size; endfunction'))
        self.inspect(PROBE.replace('data[]', 'data[3]'))
        self.inspect(PROBE.replace('byte data[]', 'bit [2:0] data')
                     .replace('byte values[4]', 'bit [0:3] values'))


if __name__ == '__main__':
    unittest.main()
