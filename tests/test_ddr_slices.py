# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Detect narrow comparisons and a one-pair transposition in packed buses."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

SHORT, SWAP = 'KL-RTL-039', 'KL-RTL-040'
OPTIONS = ('--profile', 'rtl', '--check', SHORT, '--check', SWAP)
COMPARE = """module m(input logic [63:0] a, b, input int unsigned i, j, output logic hit);
  assign hit = a[16*i +: 15] == b[16*j +: 15];
endmodule
"""
SWAPPED = '{addr[29:22], addr[20], addr[21], addr[19:14]}'
MAPPING = f"""module m(input logic [29:4] addr, other, input int i, output logic [15:0] row);
  assign row = {SWAPPED};
endmodule
"""


class DdrSlicesTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *OPTIONS, path)
        self.assertCountEqual(ids(report), expected)
        hits = report['findings']
        for f in hits:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in hits]

    def test_both_lanes_omit_msb(self):
        for op in ('==', '!=', '===', '!=='):
            with self.subTest(op=op):
                src = COMPARE.replace('==', op).replace('16*j', 'j*16')
                (site, evidence), = self.inspect(src, SHORT)
                self.assertEqual(site, '15')
                self.assertEqual(evidence, dict(left='a', right='b', stride=16,
                                                comparedWidth=15, omittedOffset=15))

    def test_generate_and_parameter(self):
        src = """module m #(parameter int W = 16)(
    input logic [63:0] bank, row, input int idx, output logic [3:0] hit);
  for (genvar i = 0; i < 4; i++) begin : g
    assign hit[i] = bank[W*idx +: W-1] == row[W*i +: W-1];
  end
endmodule
"""
        (site, evidence), = self.inspect(src, SHORT)
        self.assertEqual(site, 'W-1')
        self.assertEqual(evidence['stride'], 16)
        self.inspect(src.replace('+: W-1', '+: W'))

    def test_comparison_controls(self):
        for old, new in [('+: 15', '+: 16'), ('+: 15', '+: 14'), ('+: 15', '-: 15'),
                         ('16*j', '8*j'), ('16*j', 'j'), ('16*i', '16*i+1'),
                         ('16*i', 'j*i'), ('63:0', '62:0'), ('63:0', '64:1'),
                         ('logic [63:0]', 'logic signed [63:0]'), ('==', '>'),
                         ('b[16*j +: 15]', 'b[14:0]')]:
            with self.subTest(old=old, new=new):
                self.inspect(COMPARE.replace(old, new))

    def test_swapped_pair(self):
        (site, evidence), = self.inspect(MAPPING, SWAP)
        self.assertEqual(site, 'addr[20]')
        self.assertEqual(evidence, dict(signal='addr', msb=29, lsb=14,
                                        firstIndex=20, secondIndex=21))
        self.inspect(MAPPING.replace('20]', '19+1]'), SWAP)

    def test_mapping_controls(self):
        for replacement in [
            'addr[29:14]',
            '{addr[29:22], addr[21], addr[20], addr[19:14]}',
            '{addr[29:22], addr[20], other[21], addr[19:14]}',
            '{addr[29:22], addr[20], addr[21], other[19:14]}',
            '{addr[29:22], addr[20], addr[20], addr[19:14]}',
            '{addr[29:22], addr[19], addr[21], addr[19:14]}',
            '{addr[29:22], addr[20], addr[21], addr[18:13]}',
            '{addr[28:21], addr[20], addr[21], addr[19:14]}',
            '{addr[29:22], addr[i], addr[21], addr[19:14]}',
            '{addr[29:22], addr[20], addr[21], addr[19], addr[18:14]}',
        ]:
            with self.subTest(replacement=replacement):
                self.inspect(MAPPING.replace(SWAPPED, replacement))

    def test_independent_selection(self):
        for text, rule in [(COMPARE, SWAP), (MAPPING, SHORT)]:
            self.assertEqual(ids(self.check(0, '--check', rule, self.write(text))), [])


if __name__ == '__main__':
    unittest.main()
