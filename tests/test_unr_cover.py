# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check necessary terms of one sampled UNR reference cover."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

BIT, DOMAIN = 'KL-COV-004', 'KL-COV-005'
HEADER = """module m(input logic clk, en, input logic [1:0] q, r, input logic [4:3] off,
         input logic [0:1] up);
  typedef enum logic [1:0] {IDLE, EXEC, RESP, DENY} state_t;
  state_t state;
"""
CONFLICT = "en && (q == 2'd2) && q[0]"
EXHAUSTIVE = '!(state == IDLE || state == EXEC || state == RESP || state == DENY)'


class UnrCoverTest(CliTestCase):
    def inspect(self, expr, expected=(), *, kind='cover', edge='posedge clk',
                rules=(BIT, DOMAIN), header=HEADER):
        source = header + f'  cp: {kind} property (@({edge}) {expr});\nendmodule\n'
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        options = [option for rule in rules for option in ('--check', rule)]
        report = self.check(0, '--profile', 'tb', *options, path)
        self.assertCountEqual(ids(report), expected)
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['evidence']['clock'], edge)
            self.assertNotIn('remedies', f)
        return [(span(source.encode(), f['location']), f) for f in report['findings']]

    def test_whole_value_and_bit(self):
        (site, f), = self.inspect(CONFLICT, [BIT])
        self.assertEqual(site, 'q[0]')
        self.assertEqual(f['evidence'], dict(signal='q', value=2, width=2, clock='posedge clk',
                                             index=0, lsbOffset=0, requiredBit=1))
        self.assertEqual([r['line'] for r in f['relatedLocations']], [5, 1])
        for expr, site, offset in (
            ("!q[1] && 2'd2 == q", 'q[1]', 1),
            ("off == 2'd2 && off[3]", 'off[3]', 0),
            ("disable iff (!en) up == 2'd2 && !up[0]", 'up[0]', 1),
        ):
            with self.subTest(expr=expr):
                (loc, f), = self.inspect(expr, [BIT], edge='negedge clk')
                self.assertEqual(loc, site)
                self.assertEqual(f['evidence']['lsbOffset'], offset)

    def test_same_sample_only(self):
        for expr in ("q == 2'd2 && !q[0]", "q == 2'd2 && r[0]", "q == 2'd2 && q[en]",
                     "q == 2'd2 || q[0]", "q == 2'bx0 && q[0]", "q == 2'd2 ##1 q[0]",
                     "q == 2'd2 && (en || q[0])", "!(q == 2'd2 && !q[0])",
                     "off == 2'd2 && off[4]", "up == 2'd2 && up[0]"):
            with self.subTest(expr=expr):
                self.inspect(expr)
        self.inspect(CONFLICT, kind='assert')
        self.inspect(CONFLICT, rules=[DOMAIN])
        self.inspect(CONFLICT, edge='posedge clk iff en')

    def test_exhaustive_exclusions(self):
        (site, f), = self.inspect('en && ' + EXHAUSTIVE, [DOMAIN])
        self.assertEqual(site, 'state == DENY')
        self.assertEqual(f['evidence'], dict(signal='state', width=2, clock='posedge clk',
                                             excludedValues=4))
        self.assertEqual(f['relatedLocations'][0]['line'], 4)
        self.inspect("q != 2'd0 && q != 2'd1 && q != 2'd2 && 2'd3 != q", [DOMAIN])
        self.inspect("en != 1'b0 && en != 1'b1", [DOMAIN])
        self.inspect(EXHAUSTIVE, rules=[BIT])

    def test_incomplete_or_four_state_exclusions(self):
        # Three enum labels cannot exhaust a two-bit representation.
        self.inspect(EXHAUSTIVE.replace(' || state == DENY', ''),
                     header=HEADER.replace(', DENY', ''))
        for expr in ("q != 2'd0 && q != 2'd1 && q != 2'd2 && q != 2'd2",
                     "q != 2'd0 && q != 2'd1 && q != 2'd2 && r != 2'd3",
                     "q != 2'd0 && q != 2'd1 && q != 2'd2 && q != 2'bxx",
                     "en !== 1'b0 && en !== 1'b1", "en != 1'b0 || en != 1'b1",
                     'en || ' + EXHAUSTIVE, EXHAUSTIVE.replace(' || ', ' && ')):
            with self.subTest(expr=expr):
                self.inspect(expr)


if __name__ == '__main__':
    unittest.main()
