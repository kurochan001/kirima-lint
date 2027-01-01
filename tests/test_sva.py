# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest
from harness import CliTestCase, ids

OPTIONS = ('--profile', 'tb', '--check', 'KL-SVA-001', '--check', 'KL-SVA-002')


class SvaTest(CliTestCase):
    def inspect(self, property_body, expected=(), kind='assert', edge='posedge', status=0):
        src = f'''module m(input logic clk,a,b,rst);
    {kind} property (@({edge} clk) {property_body});
endmodule'''
        path = self.write(src)
        if status == 0:
            self.assertTrue(self.check(0, '--profile', 'tb', path)['clean'])
        r = self.check(status, *OPTIONS, path)
        self.assertEqual(ids(r), list(expected), r)
        return r['findings']

    def test_history(self):
        f, = self.inspect('a == $past(b)', ['KL-SVA-001'])
        self.assertEqual(f['severity'], 'advice')
        self.assertEqual(f['evidence'], dict(clock='posedge clk', sampledSignal='b',
                                             fourState=True, depth=1, disableIff=False))
        self.assertEqual(len(f['relatedLocations']), 2)
        f, = self.inspect('$past(a, 2) != b', ['KL-SVA-001'], edge='negedge')
        self.assertEqual(f['evidence']['clock'], 'negedge clk')
        self.assertEqual(f['evidence']['depth'], 2)
        self.inspect('a == $past(b) && rst')
        self.inspect('disable iff (!rst) a == $past(b)')
        self.inspect('a |=> b == $past(a)')
        self.inspect('a == $past(b)', kind='cover')
        self.inspect('a == $past(b, 1, rst)')

    def test_constant_antecedent(self):
        for op in ['|->', '|=>']:
            f, = self.inspect(f'1 {op} b', ['KL-SVA-002'])
            self.assertEqual(f['evidence']['implication'], op)
            self.assertEqual(f['severity'], 'advice')
            self.inspect(f'a {op} b')
            self.inspect(f'disable iff (rst) 1 {op} b')
            self.inspect(f'0 {op} b', ['slang/seq-no-match'], status=1)

    def test_default_disable(self):
        # IEEE 1800-2023 16.15
        src = """module m(input logic clk, a, b, rst);
  DEFAULT
  assert property (@(posedge clk) a == $past(b));
  if (1) begin : nested
    assert property (@(posedge clk) 1 |=> b);
  end
endmodule
module other(input logic rst);
  default disable iff (rst);
endmodule"""
        self.assertEqual(ids(self.check(0, *OPTIONS, self.write(src.replace('DEFAULT', '')))),
                         ['KL-SVA-001', 'KL-SVA-002'])
        path = self.write(src.replace('DEFAULT', 'default disable iff (rst);'))
        self.assertTrue(self.check(0, *OPTIONS, path)['clean'])

    def test_conditional_assertion(self):
        # IEEE 1800-2023 16.14.6
        src = """module m(input logic clk, a, b, ready);
  always @(posedge clk) begin
    GATE assert property (@(posedge clk) a == $past(b));
    GATE assert property (@(posedge clk) 1 |=> b);
  end
endmodule"""
        for gate in ('', 'for (int i = 0; i < 2; i++)'):
            with self.subTest(gate=gate):
                path = self.write(src.replace('GATE', gate))
                self.assertEqual(ids(self.check(0, *OPTIONS, path)), ['KL-SVA-001', 'KL-SVA-002'])
        for gate in ('if (ready)', 'if (!ready) $display; else'):
            with self.subTest(gate=gate):
                path = self.write(src.replace('GATE', gate))
                self.assertTrue(self.check(0, *OPTIONS, path)['clean'])


if __name__ == '__main__':
    unittest.main()
