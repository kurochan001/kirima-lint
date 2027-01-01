# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Assertions whose sequence can stay pending for the whole run."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

RULE = 'KL-SVA-021'


class SemanticsSvaTest(SemanticsCase):
    def sva(self, body, count=0, kind='assert', extra=''):
        return self.lint(f'''module m(input logic clk, rst, req, ack, done);
  {extra}
  {kind} property (@(posedge clk) {body});
endmodule''', RULE, count)

    def test_unbounded_consequent(self):
        for body, operator, text in (
                ('req |-> ##[1:$] ack', '##[1:$]', '##[1:$]'),
                ('req |=> ##[0:$] ack ##1 done', '##[0:$]', '##[0:$]'),
                ('disable iff (rst) req |-> ##[+] ack', '##[1:$]', '##[+]'),
                ('req |-> ##1 done ##[*] ack', '##[0:$]', '##[*]'),
                ('req |-> ack[->1]', '[->1]', 'ack[->1]'),
                ('req |=> done ##1 ack[=2]', '[=2]', 'ack[=2]')):
            with self.subTest(body=body):
                source, (item,) = self.sva(body, 1)
                self.assertEqual(item['evidence'], {
                    'operator': operator, 'strength': 'weak', 'position': 'consequent'})
                self.assertEqual(span(source, item['location']), text)
                self.assertTrue(self.related(source, item)[0].startswith('assert property'))

    def test_property_without_implication(self):
        source, (item,) = self.sva('##[1:$] ack', 1)
        self.assertEqual(item['evidence']['position'], 'property')

    def test_named_sequence_and_property(self):
        extra = '''sequence reply; ##[1:$] ack; endsequence
  property answered; req |-> reply; endproperty'''
        self.sva('req |-> reply', 1, extra=extra)
        self.sva('answered', 1, extra=extra)

    def test_bounded_or_strong(self):
        for body in ('req |-> ##[1:8] ack', 'req |-> strong(##[1:$] ack)',
                     'req |-> weak(##[1:$] ack)', 'req |-> s_eventually ack',
                     'req ##[1:$] ack |-> done', 'req |-> done[*1:$] ##1 ack',
                     'req |-> done throughout ack[->1]', 'req |-> ack[->2] ##1 done',
                     'req |-> ##1 ack', 'req |-> ack[*2]'):
            with self.subTest(body=body):
                self.sva(body)

    def test_other_directives(self):
        for kind in ('cover', 'assume'):
            with self.subTest(kind=kind):
                self.sva('req |-> ##[1:$] ack', kind=kind)


if __name__ == '__main__':
    unittest.main()
