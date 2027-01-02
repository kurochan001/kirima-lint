# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Waits and shared loop variables in level-sensitive processes."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

HELD = 'KL-RTL-064'
SHARED = 'KL-RTL-065'


class IssuesRtlTest(SemanticsCase):
    profile = 'rtl'

    def held(self, body, count=0, event='@*'):
        return self.lint(f'''module m(input logic a, b, clk, output logic y, z);
  integer runs;
  always {event} begin {body} end
endmodule''', HELD, count)

    def test_input_changes_during_the_wait(self):
        for body, event, site, form, signal in (
                ('y = #5 a;', '@*', '#5', 'assignment', 'a'),
                ('y = #5 a;', '@(a or b)', '#5', 'assignment', 'a'),
                ('y = a; #5 z = ~y;', '@*', '#5', 'statement', 'a'),
                ('y = a; #5; z = b;', '@(a, b)', '#5', 'statement', 'a'),
                ('if (b) #5 y = a; else y = 0;', '@*', '#5', 'statement', 'b'),
                ('case (b) 1: #5 y = a; default: y = 0; endcase', '@*', '#5', 'statement', 'b'),
                ('repeat (2) begin y = a; #5; end', '@*', '#5', 'statement', 'a'),
                ('y = a; @(posedge clk) z = ~y;', '@(a)', 'posedge clk', 'statement', 'a'),
                ('y = a; wait (b) z = ~y;', '@(a)', 'b', 'statement', 'a'),
                ('y = a; wait (!a); z = ~y;', '@*', '!a', 'statement', 'a')):
            with self.subTest(body=body, event=event):
                source, (item,) = self.held(body, 1, event)
                self.assertEqual(item['evidence'], {'signal': signal, 'form': form})
                self.assertEqual(span(source, item['location']), site)
                read, = self.related(source, item)
                self.assertTrue(read.startswith(signal))

    def test_result_follows_the_last_value(self):
        for body, event in (
                ('#5 y = a;', '@*'),
                ('y <= #5 a;', '@*'),
                ('y = #0 a;', '@*'),
                ('y = a; #0 z = ~y;', '@*'),
                ('y = #5 a;', '@(posedge clk)'),
                ('y = #5 b;', '@(posedge clk or negedge a)'),
                ('y = #5 b;', '@(a)'),                    # b is not in the list
                ('if (b) #5; y = a & b;', '@*'),          # b is read again
                ('if (b) wait (clk); y = a & b;', '@(a or b)'),
                ('wait (b); y = a;', '@(a)'),
                ('runs++; #5 y = a;', '@*'),              # the process owns runs
                ('runs = runs + 1; #5 y = a;', '@*'),
                ('y = a;', '@*')):
            with self.subTest(body=body, event=event):
                self.held(body, 0, event)

    def test_one_finding_for_each_process(self):
        self.held('y = #5 a; z = #5 b;', 1)
        self.lint('''module m(input logic a, output logic y, z);
  always @* y = #1 a;
  always @(a) z = #1 a;
endmodule''', HELD, 2)

    def test_delay_and_input_from_a_macro(self):
        # A macro has locations of its own, so only the order of evaluation counts.
        for body, count in (('if (b) `WAIT y = a & b;', 0), ('if (b) #`TIME; y = a & b;', 0),
                            ('if (b) #5; y = `BOTH;', 0), ('y = `BOTH; `WAIT z = ~y;', 1),
                            ('y = `BOTH; #5 z = ~y;', 1), ('y = a & b; #`TIME z = ~y;', 1)):
            with self.subTest(body=body):
                self.lint(f'''`define TIME 5
`define WAIT #5;
`define BOTH (a & b)
module m(input logic a, b, output logic y, z);
  always @(a or b) begin {body} end
endmodule''', HELD, count)

    def shared(self, processes, count=0, declaration='integer i;'):
        return self.lint(f'''module m(input logic clk, input logic [3:0] a, b,
  output logic [3:0] y, z);
  {declaration}
  {processes}
endmodule''', SHARED, count)

    def test_processes_restart_each_other(self):
        for declaration in ('integer i;', 'int i;', 'reg [2:0] i;'):
            with self.subTest(declaration=declaration):
                source, (item,) = self.shared(
                    'always @* for (i = 0; i < 4; i = i + 1) y[i] = a[i];\n'
                    '  always @* for (i = 0; i < 4; i = i + 1) z[i] = b[i];', 1, declaration)
                self.assertEqual(item['evidence'], {'variable': 'i', 'processes': 2})
                self.assertEqual(item['location']['line'], 5)
                self.assertEqual(len(item['relatedLocations']), 2)
        _, (item,) = self.shared('\n'.join(
            f'always @* for (i = 0; i < 1; i = i + 1) {target};'
            for target in ('y[0] = a[0]', 'y[1] = a[1]', 'z = b')), 1)
        self.assertEqual(item['evidence']['processes'], 3)

    def test_loops_that_do_not_share(self):
        loop = 'for (i = 0; i < 4; i = i + 1)'
        for processes in (
                f'always @* {loop} y[i] = a[i];',
                f'always @* begin {loop} y[i] = a[i]; {loop} z[i] = b[i]; end',
                f'always @* {loop} y[i] = a[i]; always @(posedge clk) {loop} z[i] <= b[i];',
                'always @* for (int i = 0; i < 4; i++) y[i] = a[i];'
                ' always @* for (int i = 0; i < 4; i++) z[i] = b[i];',
                f'always @* begin : one integer i; {loop} y[i] = a[i]; end'
                f' always @* begin : two integer i; {loop} z[i] = b[i]; end'):
            with self.subTest(processes=processes):
                self.shared(processes)


if __name__ == '__main__':
    unittest.main()
