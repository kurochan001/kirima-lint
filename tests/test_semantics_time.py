# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Delay values, wait fork and clocking block samples."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

DIVIDE = 'KL-TB-036'
PRECISION = 'KL-TB-037'
WAIT = 'KL-TB-038'
CLOCKING = 'KL-TB-040'


class SemanticsTimeTest(SemanticsCase):
    def delay(self, delay, rule, count=0, scale='1ns/1ps', params='parameter int PERIOD = 5;'):
        return self.lint(f'''`timescale {scale}
module m;
  {params}
  bit clk;
  always {delay} clk = ~clk;
endmodule''', rule, count)

    def test_integer_division(self):
        source, (item,) = self.delay('#(PERIOD / 2)', DIVIDE, 1)
        self.assertEqual(item['evidence'],
                         {'dividend': 5, 'divisor': 2, 'quotient': 2, 'remainder': 1})
        self.assertEqual(span(source, item['location']), 'PERIOD / 2')
        self.assertTrue(self.related(source, item)[0].startswith('/ 2'))
        self.delay('#(PERIOD / 2 + 1)', DIVIDE, 1)
        self.delay('#(1 / 2)', DIVIDE, 1)
        self.delay('#(PERIOD / 2)', DIVIDE, 1, params='parameter time PERIOD = 5ns;')

    def test_exact_or_real_division(self):
        for value in ('#(PERIOD / 2.0)', '#(PERIOD / 5)', '#5', '#(PERIOD * 2)'):
            with self.subTest(value=value):
                self.delay(value, DIVIDE)
        self.delay('#(PERIOD / 2)', DIVIDE, params='parameter int PERIOD = 10;')
        self.delay('#(PERIOD / 2)', DIVIDE, params='parameter realtime PERIOD = 5;')
        self.delay('#(period / 2)', DIVIDE, params='int period = 5;')

    def test_division_uses_the_elaborated_value(self):
        source = '''module m #(parameter int PERIOD = 10);
  bit clk;
  always #(PERIOD / 2) clk = ~clk;
endmodule'''
        self.lint(source, DIVIDE)
        self.lint(source, DIVIDE, 1, '-G', 'PERIOD=7')

    def test_rounded_literal(self):
        for value, requested, applied in (('0.4', 0.4, 0.0), ('1.5ns', 1.5, 2.0), ('2.5', 2.5, 3.0),
                                          ('100ps', 0.1, 0.0)):
            with self.subTest(value=value):
                source, (item,) = self.delay('#' + value, PRECISION, 1, '1ns/1ns')
                self.assertEqual(item['evidence'], {
                    'requested': requested, 'applied': applied, 'unit': '1ns',
                    'precision': '1ns'})
                self.assertEqual(span(source, item['location']), value)
        self.delay('#1.25', PRECISION, 1, '10ns/1ns')
        _, (item,) = self.delay('#510ps', PRECISION, 1, '10ns/1ns')
        self.assertEqual((item['evidence']['requested'], item['evidence']['applied']), (0.051, 0.1))
        self.delay('#(PERIOD / 2.0)', PRECISION, 1, '1ns/1ns')

    def test_representable_delay(self):
        for value, scale in (('#0.4', '1ns/100ps'), ('#1.5ns', '1ns/1ps'), ('#3', '1ns/1ns'),
                             ('#2.0', '1ns/1ns'), ('#1.2', '10ns/1ns'), ('#0.001', '1ns/1ps'),
                             ('#(1000.0 / 300)', '1ns/1ps'), ('#(PERIOD / 2.0)', '1ns/100ps')):
            with self.subTest(value=value, scale=scale):
                self.delay(value, PRECISION, scale=scale)

    def test_precision_of_each_element(self):
        self.lint('''`timescale 1ns/1ps
package p;
  class c;
    task run; #0.4; endtask
  endclass
endpackage
`timescale 1ns/1ns
module m;
  p::c item = new;
  initial begin item.run(); #0.4; end
endmodule''', PRECISION, 1)
        # Without a time scale the unit itself depends on the tool.
        self.lint('module m; initial #0.4 $display; endmodule', PRECISION)

    def fork(self, body, count=0):
        return self.lint(f'''module m(input logic clk, done);
  task automatic watch; forever @(posedge clk) $display(done); endtask
  task automatic drive; repeat (3) @(posedge clk); endtask
  task automatic until_done; forever begin @(posedge clk); if (done) break; end endtask
  initial begin
    {body}
  end
endmodule''', WAIT, count)

    def test_wait_for_an_endless_child(self):
        for body in ('fork watch(); join_none drive(); wait fork; $display("end");',
                     'fork drive(); watch(); join_any wait fork; $display("end");',
                     'fork forever #1 $display(done); join_none wait fork; $finish;',
                     'fork begin drive(); watch(); end join_none wait fork; $finish;',
                     'fork watch(); join_none begin wait fork; end $finish;'):
            with self.subTest(body=body):
                source, (item,) = self.fork(body, 1)
                self.assertEqual(item['evidence'],
                                 {'loop': 'forever', 'waits': 'all immediate children'})
                self.assertEqual(span(source, item['location']), 'wait fork;')
                child, loop, after = self.related(source, item)
                self.assertTrue(child.startswith('fork'))
                self.assertTrue(loop.startswith('forever'))
                self.assertTrue(after.startswith('$'))

    def test_children_that_can_end(self):
        for body in ('fork drive(); join_none wait fork; $finish;',
                     'fork until_done(); join_none wait fork; $finish;',
                     'fork watch(); join_none disable fork; wait fork; $finish;',
                     'fork : all watch(); join_none drive(); disable all; wait fork; $finish;',
                     'fork watch(); join_none fork begin fork drive(); join_none wait fork; '
                     '$display; end join $finish;',
                     'if (done) fork watch(); join_none wait fork; $finish;'):
            with self.subTest(body=body):
                self.fork(body)

    def test_last_statement_keeps_the_process(self):
        self.fork('fork watch(); join_none wait fork;')

    def clocking(self, body, count=0, event='posedge clk'):
        return self.lint(f'''interface bus_if(input logic clk);
  logic [7:0] data;
  logic ready;
  clocking cb @(posedge clk); input data; output ready; endclocking
endinterface
module m(input logic clk, other);
  bus_if bus(clk);
  virtual bus_if vif;
  logic [7:0] d, got;
  clocking mon @({event}); input d; endclocking
  task automatic pause; @(mon); endtask
  initial begin
    {body}
  end
endmodule''', CLOCKING, count)

    def test_sample_after_the_raw_edge(self):
        for body, block, signal, text in (
                ('@(posedge clk); got = mon.d;', 'mon', 'd', 'mon.d'),
                ('@(posedge clk) got = mon.d;', 'mon', 'd', 'mon.d'),
                ('repeat (3) @(posedge clk); got = mon.d;', 'mon', 'd', 'mon.d'),
                ('@(posedge clk); got = bus.cb.data;', 'cb', 'data', 'bus.cb.data'),
                ('@(posedge vif.clk); got = vif.cb.data;', 'cb', 'data', 'vif.cb.data'),
                ('forever begin @(posedge clk); if (mon.d == 1) got = mon.d; end', 'mon', 'd',
                 'mon.d'),
                ('do @(posedge clk); while (mon.d != 1);', 'mon', 'd', 'mon.d')):
            with self.subTest(body=body):
                source, (item,) = self.clocking(body, 1)
                self.assertEqual(item['evidence'],
                                 {'clocking': block, 'signal': signal, 'event': 'posedge clk'})
                self.assertEqual(span(source, item['location']), text)
                wait, declared = self.related(source, item)
                self.assertTrue(wait.startswith('posedge'), wait)
                self.assertTrue(declared.startswith(block))

    def test_block_event_and_other_waits(self):
        for body in ('@(mon); got = mon.d;', '@(bus.cb); got = bus.cb.data;',
                     '@(posedge clk); @(mon); got = mon.d;', '@(posedge clk); #1 got = mon.d;',
                     '@(posedge clk); pause(); got = mon.d;', '@(negedge clk); got = mon.d;',
                     '@(posedge other); got = mon.d;', '@(posedge clk); bus.cb.ready <= 1;',
                     '@(posedge clk); got = d;', 'got = mon.d;',
                     '@(posedge clk iff other); got = mon.d;'):
            with self.subTest(body=body):
                self.clocking(body)
        self.clocking('@(posedge clk); got = mon.d;', event='negedge clk')


if __name__ == '__main__':
    unittest.main()
