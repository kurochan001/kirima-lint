# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Clocked toggle direction and same-slot pulse review."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

STICKY, PULSE = 'KL-RTL-035', 'KL-RTL-036'
CHECKS = ('--profile', 'rtl', '--check', STICKY, '--check', PULSE)
FLAG = """module flags(input logic clk, en, done);
  logic seen = 1'b0;
  always_ff @(posedge clk)
    if (en && done) seen <= 1'b1;
endmodule
"""
BURST = """module pulses(input logic clk, en);
  logic pulse = 1'b0;
  always @(posedge clk) begin
    pulse = 1'b1;
    pulse = 1'b0;
  end
endmodule
"""


class UnrToggleTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *CHECKS, path)
        self.assertCountEqual(ids(report), expected)
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(src.encode(), f['location']), f['evidence']['signal'])
        return report['findings']

    def test_missing_direction(self):
        for initial, value, direction in [(0, 1, 'fall'), (1, 0, 'rise')]:
            with self.subTest(direction=direction):
                src = FLAG.replace("= 1'b0", f"= '{initial}").replace("<= 1'b1", f"<= '{value}")
                f, = self.inspect(src, STICKY)
                self.assertEqual(f['evidence'], dict(signal='seen', clock='clk', edge='posedge',
                                                     initialValue=initial, writeValue=value,
                                                     missingDirection=direction))
                self.assertEqual([p['line'] for p in f['relatedLocations']], [2, 4])
                self.assertEqual(ids(self.check(0, '--check', PULSE, 'input.sv')), [])

    def test_independent_flags(self):
        src = FLAG.replace('  always_ff', "  logic lost = 1'b0;\n  always_ff").replace(
            '    if', '  begin\n    if').replace(
            'endmodule', "    if (en && !done) lost <= 1'b1;\n  end\nendmodule")
        self.assertEqual({f['evidence']['signal'] for f in self.inspect(src, STICKY, STICKY)},
                         {'seen', 'lost'})

    def test_other_writes_or_uncertain_values(self):
        for old, new in [
                ("= 1'b0", ''), ("= 1'b0", "= 1'bx"), ("= 1'b0", "= 1'b1"),
                ("<= 1'b1", "<= 1'bz"), ("<= 1'b1", "<= done"), ('<=', '='),
                ('posedge', 'negedge'), ('always_ff', 'always'), ('clk)', 'clk iff en)'),
                ('clk)', 'clk or negedge en)'), ('if (en && done) ', ''),
                ('if (en && done)', 'if (en) seen <= 0; else'),
                ('endmodule', 'initial force seen = 0;\nendmodule'),
                ('endmodule', 'endmodule\nmodule top(input logic clk,en,done);\n'
                 'flags dut(.*); initial force dut.seen = 0; endmodule')]:
            with self.subTest(old=old, new=new):
                self.inspect(FLAG.replace(old, new))
        self.inspect(FLAG.replace("if (en && done) seen <= 1'b1;",
                                  "begin if (en) seen <= 0; if (done) seen <= 1; end"))
        self.inspect(FLAG.replace("done);\n  logic seen = 1'b0;",
                                  "done, output logic seen = 1'b0);"))
        self.inspect(FLAG.replace('logic seen', 'logic [1:0] seen').replace("1'b", "2'b"))

    def test_reference_aliases(self):
        for src, name in [(FLAG, 'seen'), (BURST, 'pulse')]:
            self.inspect(src.replace('endmodule', f"""  helper sub({name});
endmodule
module helper(ref logic x);
  initial force x = 1'b0;
endmodule"""))

    def test_same_slot(self):
        for edge in ('posedge', 'negedge'):
            with self.subTest(edge=edge):
                f, = self.inspect(BURST.replace('posedge', edge), PULSE)
                self.assertEqual(f['evidence'], dict(signal='pulse', clock='clk', edge=edge,
                                                     firstValue=1, nextValue=0))
                self.assertEqual([p['line'] for p in f['relatedLocations']], [5, 3])
                self.assertEqual(ids(self.check(0, '--check', STICKY, 'input.sv')), [])

    def test_other_samples(self):
        for old, new in [
                ("pulse = 1'b1;", "pulse = 1'b0;"), ("pulse = 1'b1;", "pulse = 1'bx;"),
                ('    pulse =', '    pulse <='), ('    pulse =', '    if (en) pulse ='),
                ('    pulse =', '    #1 pulse ='), ('    pulse =', '    pulse = #1'),
                ('posedge clk', 'clk'), ('posedge clk', 'posedge clk iff en'),
                ('posedge clk', 'posedge clk or negedge en')]:
            with self.subTest(old=old, new=new):
                self.inspect(BURST.replace(old, new))
        self.inspect(BURST.replace('  always', '  logic other;\n  always').replace(
            "    pulse = 1'b0", "    other = 1'b0"))


if __name__ == '__main__':
    unittest.main()
