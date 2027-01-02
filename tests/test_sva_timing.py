# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check direct SVA implication offsets and the set of possible antecedent endpoints."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

DELAY = 'KL-SVA-008'
MATCHES = 'KL-SVA-009'
OPTS = ('--profile', 'tb', '--check', DELAY, '--check', MATCHES)


class SvaTimingTest(CliTestCase):
    def inspect(self, body, expected, *, kind='assert', event='posedge clk', disabled=False):
        disable = 'disable iff (!rst_n) ' if disabled else ''
        src = f'''module m(input logic clk,clk2,a,b,c,rst_n);
  localparam int N = 3;
  sequence s; a ##1 b; endsequence
  property p; b; endproperty
  {kind} property (@({event}) {disable}{body});
endmodule'''
        path = self.write(src)
        if kind == 'cover':
            self.assertEqual(ids(self.check(1, *OPTS, path)), ['slang/vacuous-cover'])
            return []
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, *OPTS, path)
        self.assertCountEqual(ids(report), expected)
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['evidence']['clock'], event)
            self.assertEqual(f['evidence']['disableIff'], disabled)
            self.assertIn(f['evidence']['implication'], body)
            self.assertEqual(f['relatedLocations'][0]['line'], 5)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_nonoverlapping_plus_delay(self):
        for body, text, low, high in (
            ('a |=> ##1 b', '##1', 1, 1), ('a |=> ##0 b', '##0', 0, 0),
            ('a |=> ##N b', '##N', 3, 3), ('a |=> ##(N+1) b', '##(N+1)', 4, 4),
            ('a |=> ##[1:3] b', '##[1:3]', 1, 3),
            ('a |=> ##[1:$] b', '##[1:$]', 1, None),
            ('a ##2 b |=> ##1 c', '##1', 1, 1),
            ('a |=> (##1 c)', '##1', 1, 1),
            ('a |=> ##1 b ##2 c', '##1', 1, 1),
        ):
            with self.subTest(body=body):
                (site, evidence), = self.inspect(body, [DELAY], disabled=True)
                self.assertEqual(site, text)
                self.assertEqual(evidence, dict(clock='posedge clk', disableIff=True,
                                                implication='|=>', delayMin=low, delayMax=high,
                                                offsetMin=low + 1,
                                                offsetMax=None if high is None else high + 1))

    def test_antecedent_ranges(self):
        for body, text, kind, high in (
            ('a ##[1:2] b |-> c', '##[1:2]', 'delay', 2),
            ('(a ##[1:N] b) |-> c', '##[1:N]', 'delay', 3),
            ('a ##[1:$] b |=> c', '##[1:$]', 'delay', None),
            ('a[*1:2] |-> b', '[*1:2]', 'consecutive', 2),
            ('a[*1:$] |=> b', '[*1:$]', 'consecutive', None),
        ):
            with self.subTest(body=body):
                (site, evidence), = self.inspect(body, [MATCHES], event='negedge clk')
                self.assertEqual(site, text)
                self.assertEqual((evidence['kind'], evidence['min'], evidence['max']),
                                 (kind, 1, high))

    def test_abbreviated_ranges(self):
        for body, text, kind, low in (
            ('a[+] |-> b', '[+]', 'consecutive', 1),
            ('(a[+]) |=> b', '[+]', 'consecutive', 1),
            ('a ##[+] b |-> c', '##[+]', 'delay', 1),
            ('a ##[*] b |=> c', '##[*]', 'delay', 0),
        ):
            with self.subTest(body=body):
                (site, evidence), = self.inspect(body, [MATCHES])
                self.assertEqual(site, text)
                self.assertEqual((evidence['kind'], evidence['min'], evidence['max']),
                                 (kind, low, None))
        for body, text, low in (('a |=> ##[+] b', '##[+]', 1), ('a |=> ##[*] b', '##[*]', 0)):
            with self.subTest(body=body):
                (site, evidence), = self.inspect(body, [DELAY])
                self.assertEqual(site, text)
                self.assertEqual((evidence['delayMin'], evidence['delayMax']), (low, None))
                self.assertEqual((evidence['offsetMin'], evidence['offsetMax']), (low + 1, None))

    def test_abbreviated_controls(self):
        # [*] also matches the empty sequence, like the explicit [*0:$].
        for body in ('a[*] |=> b', 'a[*0:$] |=> b', 'a |-> ##[+] b', 'a |-> b[+] ##1 c',
                     'first_match(a ##[+] b) |-> c', 'a ##1 b[+] |-> c'):
            with self.subTest(body=body):
                self.inspect(body, [])

    def test_independent_rules(self):
        self.inspect('a ##[1:2] b |=> ##1 c', [DELAY, MATCHES], disabled=True)
        for rule in (DELAY, MATCHES):
            r = self.check(0, '--profile', 'tb', '--check', rule, 'input.sv')
            self.assertEqual(ids(r), [rule])

    def test_controls(self):
        for body in ('a |=> b', 'a |-> ##1 b', 'a |-> ##[1:2] b', 'a |=> b ##1 c',
                     'a |-> b[*1:2] ##1 c', 'a ##[2:2] b |-> c', 'a[*2] |-> b',
                     'a[*0:2] |=> b', 'a[->1:2] |-> b',
                     'first_match(a ##[1:2] b) |-> c', 'a |=> @(posedge clk2) ##1 b',
                     's |=> ##1 b', 'a ##[1:2] b |-> p'):
            with self.subTest(body=body):
                self.inspect(body, [])
        for kind in ('cover', 'assume'):
            self.inspect('a ##[1:2] b |=> ##1 c', [], kind=kind)
        self.inspect('a ##[1:2] b |=> ##1 c', [], event='posedge clk iff rst_n')


if __name__ == '__main__':
    unittest.main()
