# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Comparisons decided by a widened ~, constants beyond 32 bits, and X in a set."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

NOT = 'KL-RTL-070'
OVERFLOW = 'KL-RTL-071'
MEMBER = 'KL-TB-055'


class WidenedNotTest(SemanticsCase):
    profile = 'rtl'

    def compare(self, expr, count=0):
        return self.lint(f'''module m(input logic [7:0] cnt, b, input logic [15:0] w, input logic flag,
         input logic signed [7:0] s, output logic y);
  parameter [7:0] MASK = 8'hff;
  parameter int N = 5;
  assign y = {expr};
endmodule''', NOT, count)

    def test_result_does_not_depend_on_the_value(self):
        for expr, site, width, op, result in (
                ('(~cnt == 0)', '~cnt', 8, '==', False),
                ('~cnt != 0', '~cnt', 8, '!=', True),
                ('0 == ~cnt', '~cnt', 8, '==', False),
                ('~cnt === 32\'d0', '~cnt', 8, '===', False),
                ('~cnt !== 0', '~cnt', 8, '!==', True),
                ('~flag == 1', '~flag', 1, '==', False),
                ('~cnt > 100', '~cnt', 8, '>', True),
                ('~cnt >= 100', '~cnt', 8, '>=', True),
                ('~cnt < 100', '~cnt', 8, '<', False),
                ('100 <= ~cnt', '~cnt', 8, '<=', True),
                ('~MASK == 0', '~MASK', 8, '==', False)):
            with self.subTest(expr=expr):
                source, (item,) = self.compare(expr, 1)
                self.assertEqual(span(source, item['location']), site)
                self.assertEqual(item['evidence'], {'operator': op, 'operandWidth': width,
                                                    'comparisonWidth': 32, 'result': result})
                self.assertEqual([r.split(' ')[0] for r in self.related(source, item)], [op])

    def test_signed_comparison(self):
        # The cast gives a signed value with ones in the upper bits, so it is negative.
        for expr, result in (("int'(~cnt) > 0", False), ("int'(~cnt) >= 0", False),
                             ("int'(~cnt) < 100", True), ("100 > int'(~cnt)", True),
                             ("~int'(cnt) <= 5", True), ("int'(~cnt) == 0", False),
                             # One unsigned operand makes the comparison unsigned.
                             ("int'(~cnt) > 32'd100", True)):
            with self.subTest(expr=expr):
                _, (item,) = self.compare(expr, 1)
                self.assertEqual(item['evidence']['result'], result)

    def test_through_bitwise_operators(self):
        for expr, site in (('~(cnt ^ b) == 0', '~(cnt ^ b)'), ('~(cnt & 8\'h0f) == 0', '~(cnt & 8\'h0f)'),
                           ('(~cnt | b) == 0', '~cnt'), ('(~cnt ^ b) == 0', '~cnt'),
                           ('(~cnt & ~b) == 0', '~cnt'),
                           ("(~cnt & 32'hffff_0000) == 0", '~cnt')):
            with self.subTest(expr=expr):
                source, (item,) = self.compare(expr, 1)
                self.assertEqual(span(source, item['location']), site)
                self.assertEqual(item['evidence']['operandWidth'], 8)

    def test_casts(self):
        for expr, site in (("~32'(cnt) == 0", "~32'(cnt)"), ("32'(~cnt) == 0", '~cnt')):
            with self.subTest(expr=expr):
                source, (item,) = self.compare(expr, 1)
                self.assertEqual(span(source, item['location']), site)

    def test_calculated_constant(self):
        for expr in ('~cnt == N - 1', '~cnt == 2 * N', '~cnt == -(-3)', "~cnt == ~32'hffff_ff00",
                     '(N > 4 ? N - 5 : cnt) == ~cnt'):
            with self.subTest(expr=expr):
                source, (item,) = self.compare(expr, 1)
                self.assertEqual(span(source, item['location']), '~cnt')
                self.assertEqual(item['evidence']['operandWidth'], 8)
        for expr in ('~cnt == N - 6', '~cnt == -N', '~cnt == ~N', '~(N - 1) == 0', '~(N - 1) == cnt'):
            with self.subTest(expr=expr):
                self.compare(expr)

    def test_through_a_conditional_operator(self):
        for expr, site, width, result in (
                ('~(flag ? cnt : b) == 0', '~(flag ? cnt : b)', 8, False),
                ('(flag ? ~cnt : ~b) != 0', '~cnt', 8, True),
                ('~(flag ? cnt : w[3:0]) == 0', '~(flag ? cnt : w[3:0])', 8, False),
                ('~(flag ? cnt : s[7] ? b : w[9:0]) == 0',
                 '~(flag ? cnt : s[7] ? b : w[9:0])', 10, False),
                # A full-width constant has zeros in the upper bits too.
                ('~(flag ? cnt : 0) == 0', '~(flag ? cnt : 0)', 8, False),
                ("(flag ? 32'hffff_ffff : ~cnt) == 0", '~cnt', 8, False),
                ("32'(flag ? cnt : b) == ~w[3:0]", '~w[3:0]', 4, False),
                # Only the value that the constant selects matters.
                ('~(N > 4 ? cnt : N) == 0', '~(N > 4 ? cnt : N)', 8, False)):
            with self.subTest(expr=expr):
                source, (item,) = self.compare(expr, 1)
                self.assertEqual(span(source, item['location']), site)
                self.assertEqual(item['evidence']['operandWidth'], width)
                self.assertEqual(item['evidence']['result'], result)

    def test_conditional_operator_with_an_open_result(self):
        for expr in ('(flag ? ~cnt : b) == 0', '(flag ? ~cnt : 0) == 0', '~(flag ? cnt : -1) == 0',
                     '~(flag ? 1 : 0) == 0', '~(flag ? s : s) == 0', "~(flag ? cnt : b) == 8'd0",
                     "8'(~(flag ? cnt : b)) == 0", '~(N > 5 ? cnt : N) == 0',
                     "(flag ? ~cnt : ~b) == -1", "~(flag ? cnt : 32'hx) == 0"):
            with self.subTest(expr=expr):
                self.compare(expr)

    def test_width_comes_from_the_other_operand(self):
        _, (item,) = self.compare("~cnt == 16'd0", 1)
        self.assertEqual(item['evidence']['comparisonWidth'], 16)
        # The upper byte of a 16-bit variable can be all ones, so the result is open.
        self.compare('~cnt == w')

    def test_same_width_or_masked(self):
        for expr in ("~cnt == 8'd0", "~cnt == '0", "~cnt == b", '&cnt == 1', '{~cnt} == 0',
                     "(~cnt & 8'hff) == 0", '(~cnt & 15) == 0', '!(cnt == 0)'):
            with self.subTest(expr=expr):
                self.compare(expr)

    def test_extension_the_author_accounts_for(self):
        for expr in ("~cnt == 32'hffff_ff00", '~cnt == -1', '~cnt == ~w', '~(~cnt) == 0',
                     "8'(~cnt) == 0"):
            with self.subTest(expr=expr):
                self.compare(expr)

    def test_sign_extension_and_full_width(self):
        # Sign extension copies the top bit, so ~s is zero when every bit of s is one.
        self.compare('~s == 0')
        # An unsigned operand makes the whole comparison unsigned. Zeros fill the top.
        self.compare("~s == 32'd0", 1)
        self.compare('~N == 0')


class ConstantOverflowTest(SemanticsCase):
    profile = 'rtl'

    def body(self, text, count=0):
        return self.lint(f'''module m(input logic [35:0] c36, input logic [31:0] c32, output logic y);
  {text}
endmodule''', OVERFLOW, count)

    def test_product_sum_and_power(self):
        for expr, exact, value in (
                ('125_000_000 * 30', 3750000000, -544967296),
                ('156_250_000 * 30', 4687500000, 392532704),
                ('-100_000_000 * 30', -3000000000, 1294967296),
                ('2_000_000_000 * 2 + 5', 4000000005, -294967291),
                ('125_000_000 * 30 / 1000', 3750000, -544967),
                ('125_000_000 * 30 % 1000', 0, -296),
                ('(1 << 30) * 4', 1 << 32, 0),
                ('2 ** 32', 1 << 32, 0),
                ('2 ** 64 - 1', (1 << 64) - 1, -1)):
            with self.subTest(expr=expr):
                source, (item,) = self.body(f'localparam P = {expr}; assign y = c36 > P;', 1)
                self.assertEqual(span(source, item['location']), expr)
                self.assertEqual(item['evidence'], {'exactValue': str(exact), 'value': str(value),
                                                    'width': 32, 'signed': True})
                self.assertEqual(item['relatedLocations'], [])

    def test_named_operands(self):
        source, (item,) = self.body('''localparam int unsigned CLK = 100_000_000;
  localparam int unsigned MINUTE = CLK * 60;
  assign y = c36 > MINUTE;''', 1)
        self.assertEqual(span(source, item['location']), 'CLK * 60')
        self.assertEqual(item['evidence'], {'exactValue': '6000000000', 'value': '1705032704',
                                            'width': 32, 'signed': False})
        self.assertEqual(self.related(source, item), ['CLK = 100_000_000;'])

    def test_self_determined_argument_and_comparison(self):
        self.body('localparam P = $clog2(2 ** 32);', 1)
        self.body('assign y = c32 == 100_000_000 * 60;', 1)

    def test_wider_context(self):
        for text in ('localparam logic [35:0] P = 125_000_000 * 30;',
                     'localparam longint P = 2 ** 32;',
                     "localparam P = 36'd125_000_000 * 30;",
                     # 6.24.1. A cast gives the operand the width of an assignment.
                     "localparam P = longint'(125_000_000 * 30);",
                     'assign y = c36 == 125_000_000 * 30;'):
            with self.subTest(text=text):
                self.body(text)

    def test_bits_that_survive(self):
        for text in ('localparam int unsigned P = 125_000_000 * 30;',
                     'localparam logic [31:0] P = 125_000_000 * 30;',
                     'assign y = c32 == 125_000_000 * 30;',
                     'localparam P = 1 << 31;', 'localparam P = 2 ** 31;',
                     'localparam P = 2 ** 32 - 1;', 'localparam logic [31:0] P = 2 ** 32 - 1;'):
            with self.subTest(text=text):
                self.body(text)

    def test_difference_and_sized_mask(self):
        self.body('localparam int unsigned A = 3, B = 5; localparam P = A - B;')
        self.body('localparam P = 3 - 5;')
        self.body("localparam P = {32{1'b1}} << 2;")
        self.body("localparam P = 32'h4000_0000 * 32'd8;")

    def test_branch_excluded_by_a_constant(self):
        text = '''localparam W = {};
  localparam P = W < 32 ? 2 ** W : 0;
  function automatic int f(); if (W < 32) return 2 ** W; else return 0; endfunction
  assign y = c36 > P + f();'''
        self.body(text.format(32))
        self.body(text.format(8))
        self.body(text.format(32).replace('W < 32', 'W < 33'), 2)

    def test_operand_skipped_by_a_short_circuit(self):
        text = '  localparam W = {}; initial if ({}) $display("wide");'
        for condition in ('W < 32 && c36 > 2 ** W', 'W >= 32 || c36 > 2 ** W', 'W < 32 -> c36 > 2 ** W',
                          'W > 0 && W < 32 && c36 > 2 ** W'):
            with self.subTest(condition=condition):
                # A parameter of 36 bits would also widen 2 ** W, so $clog2 keeps it at 32 bits.
                condition = condition.replace('2 ** W', '$clog2(2 ** W)')
                self.body(text.format(40, condition))
                self.body(text.format(40, condition.replace('32', '64')), 1)
                self.body(text.format(40, condition.replace('&&', '&').replace('||', '|')
                                          .replace('->', '|')), 1)

    def test_shift_count_is_left_to_slang(self):
        source = self.write('module m; localparam P = 1 << 32; endmodule')
        result = self.check(1, '--profile', 'rtl', '--check', OVERFLOW, source)
        self.assertEqual([f['ruleId'] for f in result['findings']], ['slang/shift-count-overflow'])

    def test_override_and_instances(self):
        source = self.write('''module child #(parameter T = 1, parameter int U = T * 30)(output logic [35:0] o);
  assign o = U;
endmodule
module top(output logic [35:0] a, b, c);
  child #(.T(125_000_000)) x(.o(a));
  child #(.T(125_000_000)) y(.o(b));
  child z(.o(c));
endmodule''')
        item, = self.check(0, '--profile', 'rtl', '--check', OVERFLOW, source)['findings']
        self.assertEqual((item['location']['line'], item['location']['column']), (1, 51))
        self.assertEqual(item['instances'], ['top.x', 'top.y'])


class UnknownMemberTest(SemanticsCase):
    def member(self, statement, count=0):
        return self.lint(f'''module m(input logic clk, we, input logic [7:0] data);
  localparam logic [7:0] UNKNOWN = 'x;
  int hits;
  always @(posedge clk) {statement}
  check: assert property (@(posedge clk) !we |-> hits >= 0);
endmodule''', MEMBER, count)

    def test_member_matches_everything(self):
        for member in ("'x", "'X", "8'hxx", "8'bxxzz_xxxx", "'z", 'UNKNOWN'):
            with self.subTest(member=member):
                source, (item,) = self.member(f"if (data inside {{8'h00, {member}}}) hits++;", 1)
                self.assertEqual(span(source, item['location']), member)
                self.assertEqual(item['evidence'], {'construct': 'inside', 'matches': 'all',
                                                    'width': 8, 'ignoredBits': 8})
                self.assertEqual([r.split(' ')[0] for r in self.related(source, item)], ['data'])

    def test_some_digits(self):
        for member, bits in (("8'h0x", 4), ("8'b0000_00x1", 1), ("8'b0000_?xx1", 3)):
            with self.subTest(member=member):
                _, (item,) = self.member(f'if (data inside {{{member}}}) hits++;', 1)
                self.assertEqual((item['evidence']['matches'], item['evidence']['ignoredBits']),
                                 ('partial', bits))

    def test_case_inside(self):
        source, items = self.member(
            "case (data) inside 8'h1x: hits++; 8'h2?, 'x: hits--; default: hits = 0; endcase", 2)
        self.assertEqual([span(source, i['location']) for i in items], ["8'h1x", "'x"])
        self.assertEqual([i['evidence']['construct'] for i in items], ['case inside'] * 2)
        self.assertEqual([i['evidence']['matches'] for i in items], ['partial', 'all'])

    def test_assertion(self):
        source, (item,) = self.lint('''module m(input logic clk, we, input logic [7:0] data);
  assert property (@(posedge clk) !we |-> data inside {8'h00, 'x});
endmodule''', MEMBER, 1)
        self.assertEqual(span(source, item['location']), "'x")

    def test_masks_ranges_and_other_comparisons(self):
        for statement in ("if (data inside {8'b0000_????, 8'hz0}) hits++;",
                          "if (data inside {8'b????_????}) hits++;",
                          "if (data inside {[8'd0:8'd3], 8'h10}) hits++;",
                          'if (data inside {data}) hits++;',
                          "if (data === 'x || $isunknown(data)) hits++;",
                          "case (data) 8'h0x: hits++; default: hits = 0; endcase",
                          "casez (data) 8'b0000_????: hits++; default: hits = 0; endcase"):
            with self.subTest(statement=statement):
                self.member(statement)


if __name__ == '__main__':
    unittest.main()
