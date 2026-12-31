# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Clocked status flag and counter priority at a simultaneous clear."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

PRIORITY, COUNTERS = 'KL-RTL-041', 'KL-RTL-042'
OPTS = ('--profile', 'rtl', '--check', PRIORITY, '--check', COUNTERS)
CLEAR = 'wr && sel && data[0]'
FLAG = """module status(input logic clk, rst_n, wr, sel, event_i, input logic [7:0] data,
              output logic flag, other);
  always_ff @(posedge clk) begin
    if (!rst_n) begin
      flag <= 1'b0;
      other <= 1'b0;
    end else begin
      if (wr && sel && data[0]) flag <= 1'b0;
      else if (event_i) flag <= 1'b1;
    end
  end
endmodule
"""
BANK = """module counts(input logic clk, rst_n, clear, tick, output logic [7:0] a,b,c);
  always_ff @(posedge clk) begin
    if (!rst_n || clear) begin
      a <= '0;
      b <= 8'd0;
      c <= VALUE;
    end else begin
      a <= a + 8'd1;
      b <= b + 8'd1;
      c <= c + 8'(tick);
    end
  end
endmodule
"""


class DdrResetTest(CliTestCase):
    def inspect(self, src, *rules):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *OPTS, path)
        self.assertCountEqual(ids(report), rules)
        for finding in report['findings']:
            self.assertEqual(finding['severity'], 'advice')
            self.assertNotIn('remedies', finding)
        return [(span(src.encode(), f['location']), f) for f in report['findings']]

    def test_clear_priority(self):
        (site, f), = self.inspect(FLAG, PRIORITY)
        self.assertEqual(site, CLEAR)
        self.assertEqual(f['evidence'], dict(flag='flag', priority='clear', dataSignal='data',
                                             bitIndex=0, setSignal='event_i'))
        self.assertEqual([r['line'] for r in f['relatedLocations']], [9, 2])
        self.assertEqual(ids(self.check(0, '--check', COUNTERS, 'input.sv')), [])
        direct = """module m(input logic clk, we, request, input logic [4:1] bits, output logic q);
  always_ff @(negedge clk)
    if (bits[3] && we) q <= '0;
    else if (request) q <= '1;
endmodule
"""
        (site, f), = self.inspect(direct, PRIORITY)
        self.assertEqual(site, 'bits[3] && we')
        self.assertEqual(f['evidence']['bitIndex'], 3)

    def test_other_priorities(self):
        self.inspect(FLAG.replace("if (wr && sel && data[0]) flag <= 1'b0;", "if (event_i) flag <= 1'b1;")
                     .replace("else if (event_i) flag <= 1'b1;",
                              "else if (wr && sel && data[0]) flag <= 1'b0;"))
        for old, new in [
            (CLEAR, 'wr && sel'), (CLEAR, 'data[0]'), (CLEAR, '!rst_n'),
            (CLEAR, 'wr || data[0]'), (CLEAR, 'wr && !data[0]'),
            (CLEAR, 'wr && data[data[3:1]]'), (CLEAR, 'event_i && data[0]'),
            ("flag <= 1'b1;", "other <= 1'b1;"), ("flag <= 1'b1;", "flag <= 1'b0;"),
            ("flag <= 1'b1;", 'flag <= data[1];'), ('event_i)', 'event_i && sel)'),
            ('always_ff', 'always'), ('posedge clk', 'posedge clk or negedge rst_n'),
        ]:
            with self.subTest(old=old, new=new):
                self.inspect(FLAG.replace(old, new))

    def test_nonconstant_clear(self):
        for rhs in ("rst_n ? c : 8'd0", "rst_n ? 8'(tick) : 8'd0", "8'(!rst_n)", 'c'):
            with self.subTest(rhs=rhs):
                (site, f), = self.inspect(BANK.replace('VALUE', rhs), COUNTERS)
                self.assertEqual(site, rhs)
                self.assertEqual(f['evidence'], dict(counter='c', width=8, zeroedPeers=2))
                self.assertEqual([r['line'] for r in f['relatedLocations']], [3, 10])
                self.assertEqual(ids(self.check(0, '--check', PRIORITY, 'input.sv')), [])

    def test_counter_controls(self):
        for rhs in ("8'd0", "'0", "8'bx", "8'd1"):
            with self.subTest(rhs=rhs):
                self.inspect(BANK.replace('VALUE', rhs))
        src = BANK.replace('VALUE', 'c')
        for old, new in [
            ('!rst_n || clear', '!rst_n'), ('!rst_n || clear', '!rst_n && clear'),
            ('!rst_n || clear', '!rst_n || (clear && tick)'), ('always_ff', 'always'),
            ("a <= '0;", "a <= a;"), ("a <= '0;", "a <= 8'd1;"),
            ("a <= a + 8'd1;", "a <= b + 8'd1;"), ("c <= c + 8'(tick);", "c <= c;"),
            ("a <= '0;", ''), ("a <= '0;", "b <= '0;"),
        ]:
            with self.subTest(old=old, new=new):
                self.inspect(src.replace(old, new))
        short = src.replace("      a <= '0;\n", '').replace("      a <= a + 8'd1;\n", '')
        self.inspect(short.replace('a,b,c', 'b,c'))


if __name__ == '__main__':
    unittest.main()
