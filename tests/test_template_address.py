# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Queue entry address formation and exclusive end-of-buffer checks."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

OR, END = 'KL-RTL-046', 'KL-RTL-047'
OPTIONS = ('--profile', 'rtl', '--check', OR, '--check', END)
ADDRESS = """module m(input logic [10:0] base, input logic [3:0] index, output logic [15:0] addr);
  assign addr = {base, 5'd0} | {7'd0, index, 5'd0};
endmodule
"""
CHECK = """module m(input logic [7:0] addr, input logic [3:0] len, output logic bad);
  logic [8:0] sum;
  assign sum = {1'b0, addr} + {5'd0, len};
  assign bad = sum >= 9'h100;
endmodule
"""


class TemplateAddressTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        result = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(result), list(expected))
        for f in result['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in result['findings']]

    def test_overlapping_aligned_fields(self):
        for src in (ADDRESS, ADDRESS.replace("{base, 5'd0} | {7'd0, index, 5'd0}",
                                             "{7'd0, index, 5'd0} | {base, 5'd0}")):
            (site, evidence), = self.inspect(src, OR)
            self.assertEqual(site, '|')
            self.assertEqual(evidence, dict(base='base', offset='index', overlapLsb=5,
                                            overlapMsb=8))

    def test_selected_queue(self):
        src = """module m(input logic [1:0][26:0] base, input logic [1:0][7:0] head,
         input logic q, output logic [31:0] addr);
  assign addr = {base[q], 5'd0} | {19'd0, head[q], 5'd0};
endmodule
"""
        (_, evidence), = self.inspect(src, OR)
        self.assertEqual(evidence, dict(base='base', offset='head', overlapLsb=5,
                                        overlapMsb=12))
        self.inspect(src.replace('|', '+'))

    def test_other_combinations(self):
        for src in (ADDRESS.replace('|', '+'), ADDRESS.replace('|', '^'),
                    ADDRESS.replace("7'd0", "7'd1"),
                    ADDRESS.replace("7'd0, index, 5'd0", "12'd0, index"),
                    ADDRESS.replace("7'd0, index, 5'd0", "6'd0, index, 6'd0"),
                    ADDRESS.replace("7'd0, index, 5'd0", "7'd0, index, 5'bx")):
            with self.subTest(src=src):
                self.inspect(src)

    def test_limit_in_either_direction(self):
        for condition, op in (("sum >= 9'h100", '>='), ("9'd256 <= sum", '<=')):
            src = CHECK.replace("sum >= 9'h100", condition)
            (site, evidence), = self.inspect(src, END)
            self.assertEqual(site, op)
            self.assertEqual(evidence, dict(sum='sum', addressBits=8, lengthBits=4, operator=op))

    def test_two_ranges_and_forward_references(self):
        src = """module m(input logic [31:0] src, dst, input logic [12:0] len,
         input logic read_en, write_en, output logic bad);
  logic [32:0] src_end, dst_end;
  assign bad = (read_en && src_end >= 33'h1_0000_0000) ||
               (write_en && dst_end >= 33'h1_0000_0000);
  assign src_end = {1'b0, src} + {20'd0, len};
  assign dst_end = {20'd0, len} + {1'b0, dst};
endmodule
"""
        hits = self.inspect(src, END, END)
        self.assertEqual([ev['sum'] for _, ev in hits], ['src_end', 'dst_end'])
        self.inspect(src.replace('>=', '>'))

    def test_other_boundaries_and_arithmetic(self):
        for src in (CHECK.replace('>=', '>'), CHECK.replace('>=', '<='),
                    CHECK.replace("9'h100", "9'h0ff"), CHECK.replace("9'h100", "9'h101"),
                    CHECK.replace("9'h100", "9'h080"), CHECK.replace('+', '-'),
                    CHECK.replace("5'd0", "5'd1"), CHECK.replace("1'b0", "1'b1"),
                    CHECK.replace("sum >=", "{len[0], addr} >="),
                    CHECK.replace('assign sum =', 'always_comb sum =')):
            with self.subTest(src=src):
                self.inspect(src)


if __name__ == '__main__':
    unittest.main()
