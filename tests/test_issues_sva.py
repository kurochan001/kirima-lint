# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Pass actions of vacuous successes, and assertions that stay off."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

PASS = 'KL-SVA-022'
OFF = 'KL-SVA-023'


class IssuesSvaTest(SemanticsCase):
    def action(self, text, count=0, extra=''):
        return self.lint(f'''module m(input logic clk, rst_n, a, b);
  int n;
  property p; @(posedge clk) disable iff (!rst_n) a |=> b; endproperty
  {text}
  {extra}
endmodule''', PASS, count)

    def test_action_of_a_vacuous_success(self):
        for directive in ('assert', 'assume', 'cover'):
            for prop, op in (('@(posedge clk) a |-> b', '|->'),
                             ('@(posedge clk) a ##1 a |=> b', '|=>'), ('p', '|=>'),
                             ('@(posedge clk) disable iff (!rst_n) a |-> b', '|->')):
                with self.subTest(directive=directive, prop=prop):
                    source, (item,) = self.action(f'{directive} property ({prop}) n++;', 1)
                    self.assertEqual(item['evidence'], {'operator': op, 'directive': directive})
                    self.assertEqual(span(source, item['location']), 'n++;')
        self.action('assert property (p) $info("ok"); else $error("bad");', 1)
        self.action('assert property (p) begin n++; end', 1)
        self.action('initial begin assert property (p) n++; end', 1)

    def test_action_of_a_real_match(self):
        for text in ('assert property (p);', 'assert property (p) else n++;',
                     'assert property (p) begin end else n++;', 'assert property (p) begin end',
                     'assert property (p) if ($past(a)) n++;',
                     'assert property (p) begin if ($past(a)) n++; end',
                     'assert property (@(posedge clk) a ##1 b) n++;',
                     'assert property (@(posedge clk) 1 |-> b) n++;',
                     "assert property (@(posedge clk) 1'b1 |=> b) n++;",
                     'cover property (@(posedge clk) a ##1 b) n++;',
                     'cover sequence (@(posedge clk) a ##1 b) n++;'):
            with self.subTest(text=text):
                self.action(text)

    def test_vacuous_actions_turned_off(self):
        for call in ('$assertvacuousoff;', '$assertcontrol(11);', '$assertpassoff;',
                     '$assertcontrol(7);', '$assertcontrol(n);'):
            with self.subTest(call=call):
                self.action('assert property (p) n++;', 0, f'initial {call}')
        self.action('assert property (p) n++;', 1, 'initial $assertcontrol(10);')

    def control(self, body, count=0, extra=''):
        return self.lint(f'''module m(input logic clk, rst_n, a);
  check: assert property (@(posedge clk) a);
  {body}
endmodule
{extra}''', OFF, count)

    def test_assertions_stay_off(self):
        for call, name in (('$assertoff;', '$assertoff'), ('$assertoff(0);', '$assertoff'),
                           ('$assertkill;', '$assertkill'),
                           ('$assertcontrol(4);', '$assertcontrol'),
                           ('$assertcontrol(5);', '$assertcontrol')):
            with self.subTest(call=call):
                source, (item,) = self.control(f'initial begin {call} wait (rst_n); end', 1)
                self.assertEqual(item['evidence'], {'call': name})
                self.assertTrue(span(source, item['location']).startswith(name))

    def test_assertions_come_back(self):
        for body in ('initial begin $assertoff; wait (rst_n); $asserton; end',
                     'initial begin $assertcontrol(4); wait (rst_n); $assertcontrol(3); end',
                     'initial $assertoff; always @(posedge rst_n) $asserton(0, m);',
                     'initial $assertoff(0, m.check);', 'initial $assertcontrol(4, 1);',
                     'initial if ($test$plusargs("quiet")) $assertoff;',
                     'initial $assertfailoff;', 'initial $display;'):
            with self.subTest(body=body):
                self.control(body)
        self.control('initial $assertoff;', 0, 'module other; initial #9 $asserton; endmodule')


if __name__ == '__main__':
    unittest.main()
