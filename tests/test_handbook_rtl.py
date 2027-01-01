# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check order numbers, partial loops, hidden inputs, time zero and PREADY in reset."""
import unittest

from harness import CliTestCase, ids

ORDER = '''module m(input logic clk, rst_n, push, clear, input logic [1:0] slot, output logic older);
  logic [7:0] number;
  logic [7:0] order[4];
  always_ff @(posedge clk)
    if (!rst_n) number <= 8'd0;
    else if (push) begin
      order[slot] <= number;
      number <= number + 8'd1;
    end
  assign older = order[1] < order[0];
endmodule
'''
LOOP = '''module m(input logic clk, rst_n, accept, input logic [1:0] tag, output logic busy);
  logic [3:0] waiting;
  always_ff @(posedge clk)
    if (!rst_n) waiting <= 4'd0;
    else if (accept) waiting[tag] <= 1'b1;
  always_comb begin
    busy = 1'b0;
    for (int i = 0; i < 2; i++) busy |= waiting[i];
  end
endmodule
'''
HIDDEN = '''module m(input logic clk, input logic [3:0] data, mask, output logic y);
  function automatic logic hit(input logic [3:0] value);
    return |(value & mask);
  endfunction
  assign y = hit(data);
endmodule
'''
ZERO = '''module m(input logic clk, output logic [3:0] y);
  logic [3:0] count = 4'd0;
  always_ff @(posedge clk) count <= count + 4'd1;
  always @* y = count ^ 4'd5;
endmodule
'''
READY = '''module m(input logic clk, rst_n, psel, penable, pwrite, input logic [7:0] pwdata,
         output wire pready, output logic [7:0] level);
  logic [1:0] remaining;
  assign pready = psel && penable && remaining == 2'd0;
  always_ff @(posedge clk)
    if (!rst_n) begin
      level <= 8'd0;
      remaining <= 2'd0;
    end else begin
      if (psel && !penable) remaining <= 2'd1;
      else if (remaining != 2'd0) remaining <= remaining - 2'd1;
      if (pready && pwrite) level <= pwdata;
    end
endmodule
'''


class HandbookRtlTest(CliTestCase):
    def count(self, rule, source, edits=(), *args):
        for old, new in edits:
            self.assertIn(old, source)
            source = source.replace(old, new)
        report = self.check(0, '--profile', 'rtl', '--check', rule, *args, self.write(source))
        found = [f for f in report['findings'] if f['ruleId'] == rule]
        self.assertTrue(all(f['severity'] == 'advice' for f in found))
        return [f['evidence'] for f in found]

    def each(self, rule, source, cases, expected):
        for name, edits in cases.items():
            with self.subTest(name=name):
                self.assertEqual(len(self.count(rule, source, edits)), expected)

    def test_order(self):
        evidence, = self.count('KL-RTL-058', ORDER)
        self.assertEqual(evidence, {'array': 'order', 'counter': 'number', 'width': 8,
                                    'operator': '<'})
        self.each('KL-RTL-058', ORDER, {
            'greater': [('order[1] < order[0]', 'order[1] >= order[0]')],
            'integer': [('logic [7:0] number', 'integer number'),
                        ('logic [7:0] order', 'integer order'), ("8'd", '')],
            'cleared entries': [("number <= 8'd0;", "begin number <= 8'd0; order[0] <= 8'd0; end")],
        }, 1)
        self.each('KL-RTL-058', ORDER, {
            'signed difference': [('order[1] < order[0]', "$signed(order[1] - order[0]) < 8'sd0")],
            'cleared when idle': [('else if (push)', "else if (clear) number <= 8'd0;\n else if (push)")],
            'wide enough': [('logic [7:0]', 'logic [63:0]'), ("8'd", "64'd")],
            'other source': [('order[slot] <= number;',
                              "order[slot] <= number;\n order[2] <= order[slot] - 8'd1;")],
            'equality': [('order[1] < order[0]', 'order[1] == order[0]')],
            'another array': [('order[1] < order[0]', 'order[1] < number')],
        }, 0)

    def test_order_reported_once(self):
        source = ORDER.replace('order[1] < order[0]', 'order[1] < order[0] && order[2] > order[3]')
        self.assertEqual(len(self.count('KL-RTL-058', source)), 1)

    def test_loop(self):
        evidence, = self.count('KL-RTL-059', LOOP)
        self.assertEqual(evidence, {'array': 'waiting', 'entries': 4, 'lastInLoop': 1,
                                    'index': 'tag', 'highestIndex': 3})
        self.each('KL-RTL-059', LOOP, {
            'unpacked': [('logic [3:0] waiting', 'logic waiting[4]'),
                         ("waiting <= 4'd0", "waiting <= '{default: 1'b0}")],
            'inclusive': [('i < 2', 'i <= 2')],
            'module variable': [('logic [3:0] waiting;', 'logic [3:0] waiting; integer i;'),
                                ('int i = 0', 'i = 0'), ('i++', 'i = i + 1')],
        }, 1)
        self.each('KL-RTL-059', LOOP, {
            'all entries': [('i < 2', 'i < 4')],
            'limited index': [('else if (accept)', "else if (accept && tag < 2'd2)")],
            'case on index': [('else if (accept) waiting[tag] <= 1\'b1;',
                               "else case (tag) 2'd0, 2'd1: waiting[tag] <= accept;"
                               " default: ; endcase")],
            'narrow index': [('input logic [1:0] tag', 'input logic tag')],
            'whole read': [("busy = 1'b0;", 'busy = ^waiting;')],
            'constant read': [("busy = 1'b0;", 'busy = waiting[3];')],
            'second loop': [("busy = 1'b0;",
                             "busy = 1'b0; for (int j = 0; j < 4; j++) busy |= waiting[j];")],
        }, 0)

    def test_loop_parameter(self):
        source = (LOOP.replace('module m(', 'module m #(parameter int SLOTS = 4)(')
                  .replace('i < 2', 'i < SLOTS'))
        self.assertEqual(self.count('KL-RTL-059', source), [])
        self.assertEqual(len(self.count('KL-RTL-059', source, (), '-G', 'SLOTS=2')), 1)

    def test_shift_is_not_an_evaluation(self):
        source = LOOP.replace('busy |= waiting[i];', 'busy = 1\'b0;').replace(
            'else if (accept) waiting[tag] <= 1\'b1;',
            'else begin for (int i = 0; i < 3; i++) waiting[i] <= waiting[i + 1];'
            ' waiting[tag] <= 1\'b1; end')
        self.assertEqual(self.count('KL-RTL-059', source), [])

    def test_hidden_input(self):
        evidence, = self.count('KL-RTL-060', HIDDEN)
        self.assertEqual(evidence, {'functions': ['hit'], 'signals': ['mask'],
                                    'context': 'assign'})
        always = ('assign y = hit(data);', 'always @* y = hit(data);')
        evidence, = self.count('KL-RTL-060', HIDDEN, [always])
        self.assertEqual(evidence['context'], 'always @*')
        nested = ('assign y', '''function automatic logic outer(input logic [3:0] value);
    return hit(value);
  endfunction
  assign y''')
        evidence, = self.count('KL-RTL-060', HIDDEN, [nested, ('= hit(data)', '= outer(data)')])
        self.assertEqual((evidence['functions'], evidence['signals']), (['outer'], ['mask']))
        self.each('KL-RTL-060', HIDDEN, {
            'net initializer': [('assign y = hit(data);', 'wire z = hit(data); assign y = z;')],
            'one finding per process': [always, ('hit(data)', 'hit(data) ^ hit(~data)')],
        }, 1)
        self.each('KL-RTL-060', HIDDEN, {
            'always_comb': [('assign y = hit(data);', 'always_comb y = hit(data);')],
            'clocked': [('assign y = hit(data);', 'always_ff @(posedge clk) y <= hit(data);')],
            'also read': [('hit(data);', "hit(data) && mask != 4'd0;")],
            'argument': [('] value);', '] value, mask);'), ('hit(data)', 'hit(data, mask)')],
            'constant': [('value & mask', "value & 4'd3")],
        }, 0)

    def test_table_is_not_an_input(self):
        source = HIDDEN.replace('value & mask', 'value & rom').replace(
            'function', "logic [3:0] rom;\n  initial rom = 4'd3;\n  function", 1)
        self.assertEqual(self.count('KL-RTL-060', source), [])

    def test_time_zero(self):
        evidence, = self.count('KL-RTL-061', ZERO)
        self.assertEqual(evidence, {'inputs': ['count'], 'output': 'y'})
        port = [('input logic clk,', "input logic clk, output logic [3:0] count = 4'd0,"),
                ("  logic [3:0] count = 4'd0;\n", '')]
        self.assertEqual(len(self.count('KL-RTL-061', ZERO, port)), 1)
        self.each('KL-RTL-061', ZERO, {
            'always_comb': [('always @*', 'always_comb')],
            'port input': [('input logic clk,', 'input logic clk, input logic [3:0] d,'),
                           ("count ^ 4'd5", 'count ^ d')],
            'no initial value': [("count = 4'd0;", 'count;')],
            'unknown initial value': [("count = 4'd0;", "count = 4'dx;")],
            'two-state output': [('output logic [3:0]', 'output bit [3:0]')],
            'explicit event': [('always @*', 'always @(count)')],
            'output with a value': [('output logic [3:0] y', "output logic [3:0] y = 4'd5")],
        }, 0)

    def test_time_zero_with_initial_change(self):
        source = ZERO.replace('always_ff @(posedge clk) count <= count + 4\'d1;',
                              "initial count = 4'd1;")
        self.assertEqual(self.count('KL-RTL-061', source), [])

    def test_ready(self):
        evidence, = self.count('KL-RTL-062', READY)
        self.assertEqual(evidence, {'ready': 'pready', 'reset': 'rst_n', 'activeLow': True})
        through = ('if (pready && pwrite)', 'if (done && pwrite)')
        self.each('KL-RTL-062', READY, {
            'asynchronous': [('@(posedge clk)', '@(posedge clk or negedge rst_n)')],
            'named completion': [through, ('always_ff', 'wire done = psel && pready;\n  always_ff')],
            'suffix': [('pready', 'pready_o')],
        }, 1)
        self.each('KL-RTL-062', READY, {
            'gated': [('= psel &&', '= rst_n && psel &&')],
            'reset holds it low': [("remaining <= 2'd0;\n    end else", "remaining <= 2'd1;\n    end else")],
            'always ready': [("psel && penable && remaining == 2'd0", "1'b1")],
            'not used': [('if (pready && pwrite)', 'if (penable && pwrite)')],
            'plain enable': [('rst_n', 'run')],
        }, 0)

    def test_ready_active_high_reset(self):
        source = READY.replace('!rst_n', 'reset').replace('rst_n', 'reset')
        evidence, = self.count('KL-RTL-062', source)
        self.assertFalse(evidence['activeLow'])
        self.assertEqual(self.count('KL-RTL-062', source, [('= psel &&', '= !reset && psel &&')]), [])


if __name__ == '__main__':
    unittest.main()
