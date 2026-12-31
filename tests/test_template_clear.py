# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Per-flag W1C controls and gated statistic counters in cmd_dma."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

FLAGS = """module demo(input logic clk, wr, sel, other, x, y, z, input logic [7:0] data, alt,
            output logic a, b, c);
  always_ff @(posedge clk) begin
    if (x) a <= 1'b1;
    else if (wr && sel && data[0]) a <= 1'b0;
    if (y) b <= 1'b1;
    else if (wr && sel && |data[3:0]) b <= 1'b0;
    if (z) c <= 1'b1;
    else if (wr && sel && data[2]) c <= 1'b0;
  end
endmodule
"""
COUNTS = """module m(input logic clk, rst_n, clear, valid, tick, output logic [7:0] a,b,c);
  always_ff @(posedge clk) begin
    if (!rst_n || clear) begin
      a <= rst_n && valid ? 8'd1 : 8'd0;
      b <= '0;
      c <= '0;
    end else begin
      if (valid) a <= a + 8'd1;
      if (valid && tick) b <= b + 8'd1;
      if (tick) c <= c + 8'd1;
    end
  end
endmodule
"""
W1C, COUNT = 'KL-RTL-050', 'KL-RTL-042'


class TemplateClearTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, '--profile', 'rtl', '--check', W1C, '--check', COUNT, path)
        self.assertEqual(ids(report), list(expected))
        if expected:
            f, = report['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
            return span(src.encode(), f['location']), f['evidence']

    def test_overlapping_write_bits(self):
        site, evidence = self.inspect(FLAGS, W1C)
        self.assertEqual(site, '|data[3:0]')
        self.assertEqual(evidence, dict(flag='b', dataSignal='data', left=3, right=0,
                                        overlappingFlags=2))
        self.inspect(FLAGS.replace('wr && sel && |data', '|data').replace(
            '|data[3:0]', '|data[3:0] && sel && wr'), W1C)
        self.inspect(FLAGS.replace('[7:0]', '[0:7]').replace('[3:0]', '[0:3]'), W1C)

    def test_disjoint_or_unrelated_controls(self):
        for old, new in [('|data[3:0]', 'data[1]'), ('|data[3:0]', '&data[3:0]'),
                         ('|data[3:0]', '|alt[3:0]'), ('[3:0]', '[7:4]'),
                         ('sel && data[2]', 'other && data[2]'), ('data[2]', 'data[0]'),
                         ('always_ff', 'always'), ('posedge clk', 'posedge clk or negedge sel')]:
            with self.subTest(old=old, new=new):
                self.inspect(FLAGS.replace(old, new))

    def test_counter_bank_with_enables(self):
        site, evidence = self.inspect(COUNTS, COUNT)
        self.assertEqual(site, "rst_n && valid ? 8'd1 : 8'd0")
        self.assertEqual(evidence, dict(counter='a', width=8, zeroedPeers=2))
        self.inspect(COUNTS.replace(site, "'0"))
        self.inspect(COUNTS.replace("c + 8'd1;", "c + 8'd1; else c <= '0;"))
        self.inspect(COUNTS.replace("c + 8'd1", "b + 8'd1"))
        self.assertEqual(ids(self.check(0, '--check', W1C, self.write(COUNTS))), [])


if __name__ == '__main__':
    unittest.main()
