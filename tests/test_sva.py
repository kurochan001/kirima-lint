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


if __name__ == '__main__':
    unittest.main()
