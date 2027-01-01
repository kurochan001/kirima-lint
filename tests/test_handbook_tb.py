# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check limits with X, fixed vector widths, covers and tool-specific assertion forms."""
import unittest

from harness import CliTestCase

LIMIT = '''module model(input logic clk, input logic [7:0] x, output logic [7:0] y, output logic valid);
  always_ff @(posedge clk) begin y <= x; valid <= 1'b1; end
endmodule
module tb(input logic clk, input logic [7:0] x, limit);
  logic [7:0] y, held;
  logic valid;
  integer error;
  model dut(.clk, .x, .y, .valid);
  task fail(input string text); $fatal(1, "%s", text); endtask
  always @(posedge clk) begin
    error = $signed(32'(y) - 32'(limit));
    if (valid && (error > 3 || -error > 3)) fail("limit");
    if (valid && y !== held) $display("changed");
    held = y;
  end
endmodule
'''
VECTOR = '''module tb #(parameter int ROWS = 2, COLS = 2)(input logic clk, input logic [7:0] data);
  logic [31:0] expected;
  always @(posedge clk)
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c < COLS; c++) expected[8*(r*COLS+c) +: 8] <= data;
endmodule
'''
COVER = '''module m(input logic clk, rst_n, d, output logic q);
  always_ff @(posedge clk) if (!rst_n) q <= 1'b0; else q <= d;
  cover property (@(posedge clk) %s);
endmodule
'''
SEQUENCE = '''module m(input logic clk, rst_n, a, b, c, input logic [3:0] v, w);
  property p;
    logic [3:0] x;
    @(posedge clk) disable iff (!rst_n) %s;
  endproperty
  check: assert property (p);
endmodule
'''
PATH = '''module child(input logic clk, output logic [2:0] q);
  logic [2:0] inner;
  always_ff @(posedge clk) begin inner <= inner + 3'd1; q <= inner; end
endmodule
module m(input logic clk, output logic [2:0] q);
  child u_child(.clk, .q);
  %s
endmodule
'''


class HandbookTbTest(CliTestCase):
    def count(self, rule, source, edits=(), *args):
        for old, new in edits:
            self.assertIn(old, source)
            source = source.replace(old, new)
        report = self.check(0, '--profile', 'tb', '--check', rule, *args, self.write(source))
        found = [f for f in report['findings'] if f['ruleId'] == rule]
        self.assertTrue(all(f['severity'] == 'advice' for f in found))
        return [f['evidence'] for f in found]

    def each(self, rule, source, cases, expected):
        for name, edits in cases.items():
            with self.subTest(name=name):
                self.assertEqual(len(self.count(rule, source, edits)), expected)

    def test_limit(self):
        evidence, = self.count('KL-TB-031', LIMIT)
        self.assertEqual(evidence, {'operator': '>', 'signal': 'y', 'compared': 'error'})
        self.each('KL-TB-031', LIMIT, {
            'direct': [('error > 3 || -error > 3', 'y > limit')],
            'negated': [('(error > 3 || -error > 3)', '!(y <= limit)')],
            'error task': [('$fatal(1, "%s", text)', '$error("%s", text)')],
        }, 1)
        check = '    held = y;'
        self.each('KL-TB-031', LIMIT, {
            'isunknown': [(check, '    if (valid && $isunknown(y)) fail("x");')],
            'reduction': [(check, "    if (valid && ^y === 1'bx) fail(\"x\");")],
            'expected value': [(check, '    if (valid && y !== x) fail("x");')],
            'not a failure': [('fail("limit")', '$display("limit")')],
            'two-state output': [('output logic [7:0] y', 'output bit [7:0] y'),
                                 ('logic [7:0] y, held;', 'bit [7:0] y, held;')],
            'other source': [("32'(y) - 32'(limit)", "32'(x) - 32'(limit)")],
            'failure in else': [('if (valid && (error > 3 || -error > 3)) fail("limit");',
                                 'if (valid && error <= 3) $display("ok"); else fail("limit");')],
        }, 0)

    def test_limit_reports_the_first_declared_output(self):
        two = [('logic valid;', 'logic valid, spare; logic [7:0] z;'),
               ('.valid);\n  task', '.valid);\n  model other(.clk, .x(limit), .y(z), .valid(spare));\n  task'),
               ("32'(y) - 32'(limit)", "32'(z) - 32'(y)")]
        evidence, = self.count('KL-TB-031', LIMIT, two)
        self.assertEqual(evidence['signal'], 'y')
        known = [('    held = y;', '    if (valid && $isunknown(y)) fail("x");')]
        evidence, = self.count('KL-TB-031', LIMIT, two + known)
        self.assertEqual(evidence['signal'], 'z')

    def test_limit_with_two_outputs(self):
        # Each output also appears in a comparison with a value of the other one.
        source = LIMIT.replace('    held = y;', '    if (x !== y + 8\'(valid)) fail("x");')
        self.assertEqual(self.count('KL-TB-031', source), [])

    def test_vector(self):
        evidence, = self.count('KL-TB-032', VECTOR)
        self.assertEqual(evidence, {'vector': 'expected', 'width': 32, 'highestBit': 31,
                                    'parameters': ['COLS', 'ROWS']})
        self.each('KL-TB-032', VECTOR, {
            'bit select': [('expected[8*(r*COLS+c) +: 8] <= data',
                            'expected[8*(r*COLS+c)+7] <= data[0]')],
            'through localparam': [('  logic [31:0]', '  localparam int N = COLS;\n  logic [31:0]'),
                                   ('c < COLS', 'c < N')],
        }, 1)
        self.each('KL-TB-032', VECTOR, {
            'same parameters': [('[31:0]', '[8*ROWS*COLS-1:0]')],
            'spare bits': [('[31:0]', '[255:0]')],
            'constant loops': [('#(parameter int ROWS = 2, COLS = 2)', ''),
                               ('  logic [31:0]', '  localparam int ROWS = 2, COLS = 2;\n  logic [31:0]')],
            'guard': [('  always @', '  initial if (ROWS * COLS > 4) $fatal(1, "size");\n  always @')],
            'elaboration guard': [('  always @', '  if (ROWS * COLS > 4) begin : g $error("size"); end\n  always @')],
        }, 0)

    def test_cover(self):
        for expr, form in [('!rst_n', 'level'), ('!rst_n ##1 rst_n', 'release'),
                           ('!rst_n ##1 !rst_n ##1 rst_n', 'release'), ('$rose(rst_n)', 'release')]:
            with self.subTest(expr=expr):
                evidence, = self.count('KL-COV-012', COVER % expr)
                self.assertEqual(evidence, {'reset': 'rst_n', 'activeLow': True, 'form': form})
        for expr in ('rst_n ##1 !rst_n', 'rst_n ##1 !rst_n ##1 rst_n', 'q ##1 !rst_n ##1 rst_n',
                     '$fell(rst_n)', '!rst_n && d', 'rst_n', 'd', 'disable iff (!rst_n) rst_n'):
            with self.subTest(expr=expr):
                self.assertEqual(self.count('KL-COV-012', COVER % expr), [])

    def test_immediate_cover(self):
        source = COVER.replace('cover property (@(posedge clk) %s);',
                               'always @(posedge clk) cover (%s);')
        self.assertEqual(len(self.count('KL-COV-012', source % '!rst_n')), 1)
        self.assertEqual(self.count('KL-COV-012', source % '!rst_n && d'), [])

    def test_cover_of_ordinary_signal(self):
        source = COVER.replace('rst_n', 'run') % '!run'
        self.assertEqual(self.count('KL-COV-012', source), [])

    def test_sequence(self):
        both, old = '5.052, 5.054', '5.052'
        for expr, form, versions in [
                ('a |=> !c[*0:6] ##1 (c && b)', 'consequentRepetition', both),
                ('a |=> !c[*1:$] ##1 (c && b)', 'consequentRepetition', both),
                ('a |=> c[->1] ##0 b', 'consequentGoto', both),
                ('a |=> c[->1] ##1 b', 'consequentGoto', both),
                ('a |=> (!a) throughout c[->1]', 'throughoutGoto', both),
                ('a |-> ##[1:5] c ##1 b', 'consequentDelayRange', old),
                ('a ##[1:5] c |-> b', 'antecedentDelayRange', old),
                ('(a, x = v) ##2 c |-> w == x', 'capturedValue', both),
                ("(a, x = v) ##1 1'b1 ##1 c |-> w == x", 'capturedValue', both),
                ('(a, x = v) ##1 c[->1] |-> w == x', 'capturedValue', both),
                ('(a, x = v) ##[1:5] c |-> w == x', 'capturedValue', both),
                ('(a, x = v) ##1 !c[*0:5] ##1 c |-> w == x', 'capturedValue', both)]:
            with self.subTest(expr=expr):
                evidence, = self.count('KL-SVA-019', SEQUENCE % expr)
                self.assertEqual(evidence, {'form': form, 'verilator': versions})
        for expr in ('a |=> c[->1]', 'a |=> c[*1:3]', 'a |=> !c[*2] ##1 c', 'a |-> ##[1:$] (c && b)',
                     'a |=> (!a) until_with c', 'a |=> (!a) throughout (##[0:5] c)',
                     'a |-> ##[1:5] (c && b)', 'a ##[1:$] c |-> b', 'a ##1 c[->1] |-> b',
                     'a ##1 !c[*0:5] ##1 c |-> b', '(a, x = v) ##1 c |-> w == x',
                     '(a, x = v) |-> ##3 (w == x)', '(a, x = v) |=> c[->1] ##0 (w == x)'):
            with self.subTest(expr=expr):
                self.assertEqual(self.count('KL-SVA-019', SEQUENCE % expr), [])

    def test_sequence_only_in_assert(self):
        source = SEQUENCE % 'a |=> c[->1] ##0 b'
        assumed = [('assert property', 'assume property')]
        self.assertEqual(self.count('KL-SVA-019', source, assumed), [])

    def test_path(self):
        for kind in ('assert', 'assume', 'cover'):
            check = f'always @(posedge clk) {kind} (u_child.inner != 3\'d7);'
            evidence, = self.count('KL-SVA-020', PATH % check)
            self.assertEqual(evidence, {'path': 'u_child.inner', 'kind': kind, 'yosys': '0.70'})
        for check in ("always @(posedge clk) assert (q != 3'd7);",
                      "initial assert (u_child.inner != 3'd7);",
                      'always @(posedge clk) $display("%0d", u_child.inner);',
                      "assert property (@(posedge clk) u_child.inner != 3'd7);"):
            with self.subTest(check=check):
                self.assertEqual(self.count('KL-SVA-020', PATH % check), [])

    def test_path_in_generate_block(self):
        check = ("if (1) begin : g logic [2:0] copy; assign copy = q; end\n"
                 "  always @(posedge clk) assert (g.copy != 3'd7);")
        self.assertEqual(self.count('KL-SVA-020', PATH % check), [])


if __name__ == '__main__':
    unittest.main()
