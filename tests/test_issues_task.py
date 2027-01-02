# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Arguments of tasks that wait, and disable of concurrent executions."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

COPY = 'KL-TB-041'
OUTPUT = 'KL-TB-042'
DISABLE = 'KL-TB-044'


class IssuesTaskTest(SemanticsCase):
    def copied(self, arguments, body, count=0):
        return self.lint(f'''interface bus; logic ready; endinterface
module m;
  logic clk, ready;
  class item; bit done; event ended; endclass
  task automatic run({arguments});
    {body}
  endtask
endmodule''', COPY, count)

    def test_wait_on_a_copy(self):
        for arguments, body, site, argument, control in (
                ('input logic c', '@(posedge c);', 'posedge c', 'c', 'event'),
                ('logic c', 'repeat (3) @(negedge c);', 'negedge c', 'c', 'event'),
                ('input logic c, r', '@(posedge c or negedge r);',
                 '(posedge c or negedge r)', 'c', 'event'),
                ('input logic r', 'wait (r);', 'r', 'r', 'wait'),
                ('input int n', 'wait (n == 3) $display(n);', 'n == 3', 'n', 'wait')):
            with self.subTest(arguments=arguments, body=body):
                source, (item,) = self.copied(arguments, body, 1)
                self.assertEqual(item['evidence'],
                                 {'argument': argument, 'task': 'run', 'control': control})
                self.assertEqual(span(source, item['location']), site)
                declared, = self.related(source, item)
                self.assertTrue(declared.startswith(argument))
        self.copied('input logic c', '@(posedge c); @(posedge c);', 1)

    def test_wait_that_can_end(self):
        for arguments, body in (
                ('ref logic c', '@(posedge c);'),
                ('const ref logic c', 'wait (c);'),
                ('virtual bus v', '@(posedge v.ready); wait (v.ready);'),
                ('item h', 'wait (h.done); @(h.ended);'),
                ('event e', '@(e); wait (e.triggered);'),
                ('input logic c', '@(posedge clk) $display(c);'),
                ('input logic c', '@(posedge clk or posedge c);'),
                ('input int n', 'wait (ready || n == 0);'),
                ('input int n', 'fork #5 n = 0; join_none wait (n == 0);'),
                ('input int n', 'fork #5 void\'($sscanf("0", "%d", n)); join_none wait (n == 0);'),
                ('output logic c', '@(posedge c);')):
            with self.subTest(arguments=arguments, body=body):
                self.copied(arguments, body)

    def output(self, body, count=0, arguments='output logic v', extra=''):
        return self.lint(f'''module m;
  logic clk, stop; {extra}
  task automatic step(); #1; endtask
  task automatic run({arguments});
    {body}
  endtask
endmodule''', OUTPUT, count)

    def test_value_that_the_caller_never_sees(self):
        for body, arguments in (
                ('v = 1; @(posedge clk); v = 0;', 'output logic v'),
                ('v = 1; #5 v = 0;', 'output logic v'),
                ('v = 1; repeat (2) @(posedge clk); v = 0;', 'inout logic v'),
                ("v = '1; step(); v = '0;", 'output logic [3:0] v'),
                ('v = stop; #5; v = 0;', 'output logic v')):
            with self.subTest(body=body):
                source, (item,) = self.output(body, 1, arguments)
                self.assertEqual(item['evidence'], {'argument': 'v', 'task': 'run'})
                self.assertTrue(span(source, item['location']).startswith('v = '))
                last, declared = self.related(source, item)
                self.assertTrue(last.startswith('v = '))
                self.assertTrue(declared.startswith('v'))

    def test_values_that_are_used(self):
        for body, arguments in (
                ('v = 1; @(posedge clk); v = 0;', 'ref logic v'),
                ('v = 1; v = 0;', 'output logic v'),               # no time passes
                ('v = 0; @(posedge clk); v = clk;', 'output logic v'),  # a default
                ('v = 0; #5; v = 0;', 'output logic v'),
                ('v = 1; #5; if (stop) return; v = 0;', 'output logic v'),
                ('v = 1; #5; $display(v); v = 0;', 'output logic v'),
                ('v = 1; #5; v = ~v;', 'output logic v'),
                ('v = 1; @(posedge clk);', 'output logic v')):
            with self.subTest(body=body):
                self.output(body, 0, arguments)

    TASK = 'task automatic work(int id); {} endtask'
    INSIDE = TASK.format('#1; if (id == 1) disable work; #5;')

    def module(self, calls, count=0, task=INSIDE):
        return self.lint(f'module m;\n  {task}\n  {calls}\nendmodule', DISABLE, count)

    def test_overlapping_calls_of_a_module_task(self):
        for calls in ('initial work(0); initial work(1);',
                      'initial fork work(0); work(1); join',
                      'initial begin fork work(0); join_none work(1); end',
                      'initial for (int i = 0; i < 3; i++)'
                      ' fork automatic int k = i; work(k); join_none',
                      'task both(); fork work(0); work(1); join endtask initial both();'):
            with self.subTest(calls=calls):
                source, (item,) = self.module(calls, 1)
                self.assertEqual(item['evidence'], {
                    'target': 'work', 'task': 'work', 'kind': 'task', 'inside': True})
                self.assertEqual(span(source, item['location']), 'disable work;')

    def test_calls_in_turn(self):
        for calls in ('initial work(0);', 'initial begin work(0); work(1); end',
                      'initial repeat (3) work(1);',
                      'initial begin fork work(0); join work(1); end',
                      'initial begin fork work(0); join_none wait fork; work(1); end',
                      'if (1) begin : g initial work(0); end',
                      'initial if ($test$plusargs("a")) work(0); else work(1);'):
            with self.subTest(calls=calls):
                self.module(calls)
        both = 'initial work(0); initial work(1);'
        for body in ('#1; if (id == 1) return; #5;', 'if (id == 1) disable work;',
                     'begin : part if (id == 1) disable part; end #5;'):
            with self.subTest(body=body):
                self.module(both, 0, self.TASK.format(body))

    def test_calls_are_followed_once(self):
        # Each function calls the next one twice, which makes 2 ** 40 call paths.
        chain = ' '.join(f'function automatic void f{i}(); f{i + 1}(); f{i + 1}(); endfunction'
                         for i in range(40)) + ' function automatic void f40(); endfunction '
        self.module(chain + 'initial begin f0(); work(0); end initial work(1);', 1)
        self.module(chain + 'initial begin f0(); work(0); work(1); end')
        # The second call of a task counts as much as the first one.
        self.module('task one(); work(0); endtask initial fork one(); one(); join', 1)
        self.module('task one(); work(0); endtask initial begin one(); one(); end')
        self.module('task automatic one(input int k); if (k > 0) one(k - 1); work(k); endtask'
                    ' initial one(3);')

    def test_shared_tasks_and_blocks(self):
        package = '''package p;
  task automatic work(); begin : part #1; disable part; end endtask
endpackage
'''
        _, (item,) = self.lint(package + '''module a; initial p::work(); endmodule
module b; initial p::work(); endmodule''', DISABLE, 1)
        self.assertEqual((item['evidence']['kind'], item['evidence']['target']), ('block', 'part'))
        self.lint(package + 'module a; initial p::work(); endmodule', DISABLE)

    def test_methods_of_any_number_of_objects(self):
        method = '''task run();
    fork begin : timer #10; end join_none
    #1 disable timer;
  endtask'''
        source, (item,) = self.lint(f'module m; class agent;\n  {method}\nendclass endmodule',
                                    DISABLE, 1)
        self.assertEqual(item['evidence'], {
            'target': 'timer', 'task': 'run', 'kind': 'block', 'inside': False})
        self.assertEqual(span(source, item['location']), 'disable timer;')
        # UVM makes a single object of the selected test.
        self.lint(f'''module m; class uvm_test; endclass
class my_test extends uvm_test;
  {method}
endclass endmodule''', DISABLE)
        self.lint('module m; class agent; task run();'
                  ' fork #10; join_none #1 disable fork; endtask endclass endmodule', DISABLE)


if __name__ == '__main__':
    unittest.main()
