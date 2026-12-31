# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check adjacent UVM state transitions and the first uses of fresh queues."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

INDEX, EMPTY, RECORDING = 'KL-UVM-019', 'KL-UVM-020', 'KL-UVM-021'
ITEM = """  class uvm_reg_item;
    function void set_value_size(int unsigned sz); endfunction
    function void set_value(int value, int unsigned idx = 0); endfunction
    function int get_value(int unsigned idx = 0); return 0; endfunction
  endclass"""
QUEUE = """  class uvm_queue #(type T = int);
    function T pop_front(); return 0; endfunction
    function T pop_back(); return 0; endfunction
    function void push_back(T value); endfunction
  endclass"""
TR = """  class uvm_transaction;
    function int begin_tr(time t = 0, int parent = 0); return 0; endfunction
    function void accept_tr(time t = 0); endfunction
    function void end_tr(); endfunction
    function void disable_recording(); endfunction
    function void enable_recording(int stream); endfunction
  endclass"""
PREFIX = f"""package uvm_pkg;
{ITEM}
{QUEUE}
{TR}
endpackage
module demo;
  import uvm_pkg::*;
  class derived extends uvm_transaction; endclass
  int n;
  int unsigned idx;
  initial begin
    automatic uvm_reg_item item = new();
    automatic uvm_reg_item other = new();
    automatic derived tr = new();
    automatic derived t2 = new();
    automatic uvm_queue #(int) q = new();
"""
SUFFIX = """
  end
endmodule
"""


class KirimaStateTest(CliTestCase):
    def inspect(self, rule, body, expected=(), prefix=PREFIX):
        source = prefix + body + SUFFIX
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(result), [rule] * len(expected))
        for f, code in zip(result['findings'], expected):
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(source.encode(), f['location']), code)
            self.assertEqual(len(f['relatedLocations']), 1)
        return [f['evidence'] for f in result['findings']]

    def test_item_size_and_index(self):
        for body, call, size, index in [
            ('item.set_value_size(2); item.set_value(5, 2);', 'item.set_value(5, 2)', 2, 2),
            ('item.set_value_size(0); n = item.get_value();', 'item.get_value()', 0, 0),
            ('item.set_value_size(0); item.set_value(9);', 'item.set_value(9)', 0, 0),
            ('item.set_value_size(2); n = item.get_value(2+1);', 'item.get_value(2+1)', 2, 3),
        ]:
            with self.subTest(body=body):
                evidence, = self.inspect(INDEX, body, [call])
                self.assertEqual(evidence['size'], size)
                self.assertEqual(evidence['index'], index)

    def test_item_boundaries(self):
        for body in ('item.set_value_size(2); item.set_value(4, 1);',
                     'item.set_value_size(2); n = item.get_value(idx);',
                     'item.set_value_size(idx); item.set_value(4, 1);',
                     'item.set_value_size(2); other.set_value(4, 2);',
                     'item.set_value_size(2); #1 item.set_value(4, 2);',
                     'item.set_value_size(0); item = other; n = item.get_value();',
                     'fork item.set_value_size(0); n = item.get_value(); join'):
            with self.subTest(body=body):
                self.inspect(INDEX, body)

    def test_fresh_queue(self):
        evidence = self.inspect(EMPTY, 'n = q.pop_front(); $display("%d", q.pop_back());',
                                ['q.pop_front()', 'q.pop_back()'])
        self.assertEqual([e['method'] for e in evidence], ['pop_front', 'pop_back'])

    def test_queue_boundaries(self):
        for body in ('q.push_back(1); n = q.pop_front();',
                     'if (n == 0) q.push_back(1); n = q.pop_front();',
                     'automatic uvm_queue #(int) alias_q = q; n = q.pop_front();',
                     'n = q.pop_front() + q.pop_back();',
                     'n = $bits(q.pop_front());',
                     "n = 1'b1 ? 0 : q.pop_back();",
                     "n = int'(1'b0 && (q.pop_front() > 0));",
                     '#1 n = q.pop_back();'):
            with self.subTest(body=body):
                self.inspect(EMPTY, body)
        self.inspect(EMPTY, 'n = q.pop_back();', prefix=PREFIX.replace('automatic uvm_queue',
                                                                      'static uvm_queue'))

    def test_recording_state(self):
        for start in ('tr.accept_tr();', '#1 n = tr.begin_tr();'):
            for call in ('tr.enable_recording(1)', 'tr.disable_recording()'):
                with self.subTest(start=start, call=call):
                    self.inspect(RECORDING, start + ' ' + call + ';', [call])

    def test_recording_boundaries(self):
        for body in ('tr.accept_tr(); t2.disable_recording();',
                     'tr.accept_tr(); #1 tr.disable_recording();',
                     'n = tr.begin_tr(); tr.end_tr(); tr.disable_recording();',
                     'fork tr.accept_tr(); tr.disable_recording(); join'):
            with self.subTest(body=body):
                self.inspect(RECORDING, body)

    def test_unrelated_packages(self):
        for rule, body in [(INDEX, 'item.set_value_size(0); item.set_value(5);'),
                           (EMPTY, 'n = q.pop_back();'),
                           (RECORDING, 'tr.accept_tr(); tr.disable_recording();')]:
            with self.subTest(rule=rule):
                self.inspect(rule, body, prefix=PREFIX.replace('uvm_pkg', 'user_pkg'))


if __name__ == '__main__':
    unittest.main()
