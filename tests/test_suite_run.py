# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Endless runs, lost events, synchronous drives, program exit and ignored casts."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

ENDLESS = 'KL-TB-047'
HIDDEN = 'KL-TB-048'
DRIVE = 'KL-TB-049'
PROGRAM = 'KL-TB-052'
CAST = 'KL-TB-053'


class EndlessRunTest(SemanticsCase):
    def test_no_termination(self):
        for body, kind in (('always #5 clk = ~clk;', 'always'),
                           ('initial forever #5 clk = ~clk;', 'forever'),
                           ('always begin #5 clk = 0; #5 clk = 1; end', 'always')):
            with self.subTest(body=body):
                source, (item,) = self.lint(
                    f'module m; bit clk; {body} initial #20 $display("end"); endmodule', ENDLESS, 1)
                self.assertEqual(item['evidence'],
                                 {'process': kind, 'signal': 'clk', 'termination': 'none'})
                self.assertEqual(span(source, item['location']), '#5')

    def test_one_finding_for_many_clocks(self):
        self.lint('module m; bit a, b; always #5 a = ~a; always #7 b = ~b; endmodule', ENDLESS, 1)

    def test_terminated_run(self):
        for end in ('initial #20 $finish;', 'initial #20 $stop;', 'initial #20 $fatal(1, "end");',
                    'task t; #1 $finish; endtask initial t();',
                    'initial #20 run_test(); task run_test(); endtask',
                    # slang does not know this task. The $finish next to it still counts.
                    'initial begin #20 $vendor_task(clk); $finish; end'):
            with self.subTest(end=end):
                source = f'module m; bit clk; always #5 clk = ~clk; {end} endmodule'
                if 'vendor' in end:
                    args = ('--profile', 'tb', '--check', ENDLESS, self.write(source))
                    self.assertNotIn(ENDLESS, self.invoke(*args).stdout)
                else:
                    self.lint(source, ENDLESS)

    def test_program_or_no_generator(self):
        self.lint('''program p(input bit clk); initial repeat (3) @(posedge clk); endprogram
module m; bit clk; always #5 clk = ~clk; p u(clk); endmodule''', ENDLESS)
        for body in ('initial repeat (9) #5 clk = ~clk;', 'always @(posedge clk) #1 n++;',
                     'initial forever begin #5 clk = ~clk; if (n == 9) break; n++; end',
                     'initial begin : run forever #5 clk = ~clk; end initial #50 disable run;'):
            with self.subTest(body=body):
                self.lint(f'module m; bit clk; int n; {body} endmodule', ENDLESS)


class HiddenChangeTest(SemanticsCase):
    def tb(self, waiter, change, count=0):
        return self.lint(f'''module m;
  logic go = 0, a = 0, b = 0;
  int n;
  {waiter}
  initial begin {change} end
endmodule''', HIDDEN, count)

    def test_lost_level(self):
        for wait, change in (('wait (go)', '#5 go = 1; go = 0;'),
                             ('wait (go == 1)', '#5 go = 1; n = 3; go = 0;'),
                             ('wait (!go)', '#5 go = 0; go = 1;')):
            with self.subTest(wait=wait):
                source, (item,) = self.tb(f'initial begin {wait}; n++; end', change, 1)
                self.assertEqual(item['evidence'],
                                 {'form': 'level', 'signal': 'go', 'earlier': 'go'})
                self.assertEqual(span(source, item['location']), change.split('; ')[-1][:-1])

    def test_lost_event(self):
        for wait, change, form, earlier in (
                ('always @(posedge go) n++;', '#5 go = 1; go = 0; go = 1;', 'edge', 'go'),
                ('initial begin repeat (2) @(posedge a or posedge b); n++; end',
                 '#5 a = 1; b = 1;', 'repeat', 'a'),
                ('initial n = repeat (2) @(posedge a or posedge b) 3;',
                 '#5 a = 1; b = 1;', 'repeat', 'a')):
            with self.subTest(wait=wait):
                _, (item,) = self.tb(wait, change, 1)
                self.assertEqual(item['evidence']['form'], form)
                self.assertEqual(item['evidence']['earlier'], earlier)

    def test_time_passes(self):
        for change in ('#5 go = 1; #1 go = 0;', '#5 go = 1; #0 go = 0;', '#5 go = 1; @(a) go = 0;',
                       '#5 go = 1; wait (a); go = 0;', '#5 go <= 1; go <= 0;'):
            with self.subTest(change=change):
                self.tb('initial begin wait (go); n++; end', change)

    def test_one_event_is_enough(self):
        for wait, change in (('initial begin wait (go); n++; end', '#5 go = 0; go = 1;'),
                             ('initial begin wait (go); n++; end', '#5 go = a; go = b;'),
                             ('always @(posedge go) n++;', '#5 go = 1; go = 0;'),
                             ('always @(posedge a or posedge b) n++;', '#5 a = 1; b = 1;'),
                             ('always @(go) n++;', '#5 go = 1; go = 0;'),
                             ('initial begin repeat (2) @(posedge a); n++; end',
                              '#5 a = 1; b = 1;'),
                             ('', 'go = 1; go = 0; wait (go);')):
            with self.subTest(wait=wait, change=change):
                self.tb(wait, change)


class DriveReadTest(SemanticsCase):
    def tb(self, body, count=0, skew='default output #2;'):
        return self.lint(f'''`timescale 1ns/1ns
module m;
  bit clk; logic d = 0; logic [3:0] bus;
  default clocking cb @(posedge clk); {skew} output d; output bus; endclocking
  initial begin {body} end
endmodule''', DRIVE, count)

    def test_read_before_update(self):
        for body, elapsed in (('@(cb); cb.d <= 1; $display(d);', 0.0),
                              ('@(cb); cb.d <= 1; #2 $display(d);', 2.0),
                              ('@(cb); cb.d <= 1; if (d) $display("x");', 0.0),
                              ('##1; cb.d <= 1; assert (d);', 0.0)):
            with self.subTest(body=body):
                source, (item,) = self.tb(body, 1)
                self.assertEqual(item['evidence'], {
                    'clockvar': 'd', 'signal': 'd', 'elapsed': elapsed, 'skew': 2.0})
                self.assertEqual(span(source, item['location']), 'd')
                self.assertTrue(self.related(source, item)[0].startswith('cb.d <= 1'))

    def test_default_skew_and_select(self):
        _, (item,) = self.tb('@(cb); cb.d <= 1; $display(d);', 1, '')
        self.assertEqual(item['evidence']['skew'], 0.0)
        self.tb('@(cb); cb.bus[1] <= 1; $display(bus[1]);', 1)

    def test_unknown_alignment(self):
        _, (item,) = self.tb('#3 cb.d <= 1; $display(d);', 1)
        self.assertIsNone(item['evidence']['skew'])

    def test_read_after_update_or_by_design(self):
        for body in ('@(cb); cb.d <= 1; #3 $display(d);', '@(cb); cb.d <= 1; @(cb); $display(d);',
                     '@(cb); cb.d <= 1; #1 $display(d);', '@(cb); cb.d <= 1; $strobe(d);',
                     '@(cb); $display(d); cb.d <= 1;', '@(cb); cb.d <= 1; $display(bus);',
                     '@(cb); cb.d <= 1; wait (d); $display(d);'):
            with self.subTest(body=body):
                self.tb(body)


class ProgramForkTest(SemanticsCase):
    def program(self, body, count=0, head='program p', tail='endprogram'):
        return self.lint(f'''{head};
  int n;
  {body}
{tail}''', PROGRAM, count)

    def test_last_fork(self):
        for body in ('initial fork #5 n = 1; join_none',
                     'initial begin n = 0; fork #5 n = 1; join_none end',
                     'initial begin begin fork #5 n = 1; join_none end $display(n); end'):
            with self.subTest(body=body):
                source, (item,) = self.program(body, 1)
                self.assertEqual(item['evidence'], {'program': 'p', 'join': 'join_none'})
                self.assertEqual(span(source, item['location']), 'fork')

    def test_waited_or_other_form(self):
        for body in ('initial begin fork #5 n = 1; join_none wait fork; end',
                     'initial begin fork #5 n = 1; join_none #9 $display(n); end',
                     'initial fork #5 n = 1; join', 'initial fork #5 n = 1; join_any',
                     'initial fork #5 n = 1; join_none initial #9 $display(n);'):
            with self.subTest(body=body):
                self.program(body)
        self.program('initial fork #5 n = 1; join_none', 0, 'module p', 'endmodule')


class IgnoredCastTest(SemanticsCase):
    def cast(self, body, count=0):
        return self.lint(f'''module m;
  class B; endclass
  class D extends B; int n; endclass
  typedef enum {{IDLE, BUSY}} state_t;
  initial begin
    automatic B b = new; automatic D d; automatic state_t s; automatic int k = 7;
    {body}
  end
endmodule''', CAST, count)

    def test_discarded_result(self):
        for body, name, kind in (("void'($cast(d, b)); d.n = 1;", 'd', 'class'),
                                 ("void'($cast(s, k)); $display(s.name());", 's', 'enum')):
            with self.subTest(body=body):
                source, (item,) = self.cast(body, 1)
                self.assertEqual(item['evidence'], {'destination': name, 'kind': kind})
                self.assertTrue(span(source, item['location']).startswith('$cast'))

    def test_checked_or_task_call(self):
        for body in ('$cast(d, b);', 'if (!$cast(d, b)) $error("type");',
                     'assert ($cast(d, b)) else $error("type");',
                     "void'($cast(d, b)); if (d != null) d.n = 1;",
                     "void'($cast(d, b)); if (d) d.n = 1;",
                     'k = $cast(s, k);'):
            with self.subTest(body=body):
                self.cast(body)


if __name__ == '__main__':
    unittest.main()
