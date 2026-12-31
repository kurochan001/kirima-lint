# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Distinguish where a sequence ends from the sample a consequent reads."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

PAST = 'KL-SVA-010'
AND = 'KL-SVA-011'
BOTH = ('--check', PAST, '--check', AND)


def source(body, kind='assert', edge='posedge', decl=''):
    return f'''module m(input logic clk, a, b, c, rst);
  {decl}
  {kind} property (@({edge} clk) {body});
endmodule
'''


class EndpointTest(CliTestCase):
    def inspect(self, text, rule, expected_span):
        path = self.write(text)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        other = AND if rule == PAST else PAST
        self.assertEqual(ids(self.check(0, '--profile', 'tb', '--check', other, path)), [])
        finding, = self.check(0, '--profile', 'tb', *BOTH, path)['findings']
        self.assertEqual(finding['ruleId'], rule)
        self.assertEqual(finding['severity'], 'advice')
        self.assertEqual(span(text.encode(), finding['location']), expected_span)
        self.assertNotIn('remedies', finding)
        ja, = self.check(0, '--profile', 'tb', *BOTH, '--lang', 'ja', path)['findings']
        self.assertNotEqual(finding['message'], ja['message'])
        for key in ('evidence', 'location', 'fingerprint'):
            self.assertEqual(finding[key], ja[key])
        return finding

    def test_sample_at_antecedent_end(self):
        for lhs, call in [('a', '$past(b)'), ('a ##2 c', '$past(b, 1)')]:
            with self.subTest(lhs=lhs):
                f = self.inspect(source(f'{lhs} |=> {call}'), PAST, call)
                self.assertEqual(f['evidence'], dict(clock='posedge clk', disableIff=False,
                                 implication='|=>', sampledSignal='b', depth=1,
                                 checkOffset=1, sampledOffset=0))
                self.assertEqual([p['line'] for p in f['relatedLocations']], [3, 1])
        text = source('disable iff (!rst) a |=> $past(c)', edge='negedge')
        fact = self.inspect(text, PAST, '$past(c)')['evidence']
        self.assertTrue(fact['disableIff'])
        self.assertEqual(fact['clock'], 'negedge clk')
        self.assertEqual(fact['sampledSignal'], 'c')

    def test_different_ends(self):
        for lhs, left, right, implication, start in [
            ('(a ##1 b) and (b ##2 c)', 1, 2, '|->', 2),
            ('((a ##2 b ##2 c) and (b ##1 c))', 4, 1, '|=>', 5),
            ('a and b[*3]', 0, 2, '|->', 2),
            ('(a ##1 b[*2]) and (b ##1 c)', 2, 1, '|=>', 3),
        ]:
            with self.subTest(lhs=lhs):
                text = source(f'disable iff (rst) {lhs} {implication} a')
                f = self.inspect(text, AND, 'and')
                self.assertEqual(f['evidence'], dict(clock='posedge clk', disableIff=True,
                                 implication=implication, leftEnd=left, rightEnd=right,
                                 consequentStart=start))
                self.assertEqual(len(f['relatedLocations']), 3)

    def test_controls(self):
        for expr in (
            'a |-> $past(b)', 'a |=> b == $past(c)', 'a |=> !$past(b)',
            'a |=> $past(b, 2)', 'a |=> $past(b, 1, c)', 'a |=> $past(b, 1, , @(posedge clk))',
            'a |=> $past(a && b)', 'a |=> ##1 $past(b)', 'a |=> $past(b)[*2]',
            '(a ##1 b) and (b ##1 c) |-> a', 'a[*2] and (b ##1 c) |-> a',
            '(a ##[1:2] b) and (b ##1 c) |-> a', 'a[*1:3] and b |=> c',
            'a[->2] and b |=> c', '(a ##[1:2] b) intersect (b ##1 c) |-> a',
            '(a ##1 b) or (b ##2 c) |=> a', '(a |=> b) and (b |-> c)', 'a && b |=> c',
        ):
            with self.subTest(expr=expr):
                self.assertEqual(ids(self.check(0, '--profile', 'tb', *BOTH,
                                                self.write(source(expr)))), [])
        cover = self.write(source('a |=> $past(b)', 'cover'))
        self.assertEqual(ids(self.check(1, '--profile', 'tb', *BOTH, cover)), ['slang/vacuous-cover'])
        for text in (
            source('a |=> $past(b)', 'assume'),
            source('seq and b |-> c', decl='sequence seq; a ##1 b; endsequence'),
            source('seq |=> $past(b)', decl='sequence seq; a ##1 b; endsequence'),
        ):
            with self.subTest(text=text):
                self.assertEqual(ids(self.check(0, '--profile', 'tb', *BOTH, self.write(text))), [])


if __name__ == '__main__':
    unittest.main()
