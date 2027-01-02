# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare the level in disable iff with the asynchronous reset of the registers."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-SVA-017'
LOW = 'always_ff @(posedge clk or negedge rst) if (!rst) q <= 0; else q <= req;'
HIGH = 'always_ff @(posedge clk or posedge rst) if (rst) q <= 0; else q <= req;'


class RuntimeResetTest(CliTestCase):
    def inspect(self, body, *conditions):
        source = f"""module demo(input logic clk, rst, off, req, ack, output logic q);
  {body}
endmodule
"""
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', RULE, path)
        self.assertEqual(ids(result), [RULE] * len(conditions))
        for f, text in zip(result['findings'], conditions):
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(source.encode(), f['location']), text)
            self.assertEqual(f['evidence']['reset'], 'rst')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [f['evidence'] for f in result['findings']]

    def test_opposite_level(self):
        check = 'assert property (@(posedge clk) disable iff ({}) req |=> ack);'
        e, = self.inspect(f'{LOW} {check.format("rst")}', 'rst')
        self.assertEqual(e, dict(reset='rst', activeLow=True, disabledWhen='1'))
        for condition in ('!rst', '~rst'):
            e, = self.inspect(f'{HIGH} {check.format(condition)}', condition)
            self.assertEqual(e, dict(reset='rst', activeLow=False, disabledWhen='0'))
        self.inspect(f'{LOW} {check.format("off || rst")}', 'rst')
        self.inspect(f'{LOW} {check.replace("assert", "assume").format("rst")}', 'rst')
        self.inspect(f'{LOW} cover property (@(posedge clk) disable iff (rst) req ##1 ack);', 'rst')

    def test_matching_or_unproven_level(self):
        check = 'assert property (@(posedge clk) disable iff ({}) req |=> ack);'
        for reset, condition in ((LOW, '!rst'), (LOW, '!rst || off'), (HIGH, 'rst'),
                                 (LOW, 'off'), (LOW, 'rst && off'),
                                 ('always_ff @(posedge clk) if (!rst) q <= 0; else q <= req;', 'rst'),
                                 ('assign q = req;', 'rst')):
            with self.subTest(reset=reset, condition=condition):
                self.inspect(f'{reset} {check.format(condition)}')
        other = HIGH.replace('q <=', 'r <=')
        self.inspect(f'logic r; {LOW} {other} {check.format("rst")}')

    def test_comparison_with_a_constant(self):
        check = 'assert property (@(posedge clk) disable iff ({}) req |=> ack);'
        high = ("(rst) !== '0", "rst === 1'b1", 'rst == 1', '1 == rst', 'rst != 0', "!rst == 1'b0",
                "!(rst === 1'b0)", "~rst !== 1'b1", 'rst == ON')
        decl = "localparam ON = 1'b1; "
        for condition in high:
            with self.subTest(condition=condition):
                e, = self.inspect(f'{decl}{LOW} {check.format(condition)}', condition)
                self.assertEqual(e, dict(reset='rst', activeLow=True, disabledWhen='1'))
                self.inspect(f'{decl}{HIGH} {check.format(condition)}')
        for condition in ("rst === '0", "rst !== 1'b1", "!rst != 1'b0"):
            with self.subTest(condition=condition):
                e, = self.inspect(f'{HIGH} {check.format(condition)}', condition)
                self.assertEqual(e, dict(reset='rst', activeLow=False, disabledWhen='0'))
                self.inspect(f'{LOW} {check.format(condition)}')
        self.inspect(f"{LOW} {check.format('off || rst == 1')}", 'rst == 1')

    def test_signed_reset(self):
        # IEEE 1800-2023 11.8.2. A signed comparison extends the bit to 0 or -1, an unsigned
        # one to 0 or 1. The last column has the warnings that slang gives by itself.
        never = 'slang/tautological-range-compare'
        for condition, level, others in (
                ("srst == 1'sb1", '1', []), ('srst != 0', '1', []), ('srst == -1', '1', []),
                ("srst == 32'd1", '1', []), ("srst === 1'b1", '1', ['slang/sign-compare']),
                ('~srst == 0', '1', []), ('!srst == 0', '1', []),
                ('srst == 0', '0', []), ("srst != 1'sb1", '0', []), ('-1 != srst', '0', []),
                ('~srst != 0', '0', []),
                # These have the same result for both levels.
                ('srst == 1', None, [never]), ('srst != 1', None, [never]),
                ("~srst == 32'd0", None, ['slang/sign-conversion']),
                ("srst == 32'hffff_ffff", None, ['slang/sign-compare', never])):
            for reset, released in ((LOW, '1'), (HIGH, '0')):
                with self.subTest(condition=condition, released=released):
                    path = self.write(f"""module demo(input logic clk, req, ack,
            input logic signed srst, output logic q);
  {reset.replace('rst', 'srst')}
  assert property (@(posedge clk) disable iff ({condition}) req |=> ack);
endmodule
""")
                    result = self.check(bool(others), '--profile', 'tb', '--check', RULE, path)
                    self.assertCountEqual(ids(result), others + [RULE] * (level == released))
                    for f in result['findings']:
                        if f['ruleId'] == RULE:
                            self.assertEqual(f['evidence'], dict(
                                reset='srst', activeLow=released == '1', disabledWhen=level))

    def test_comparison_without_a_level(self):
        check = 'assert property (@(posedge clk) disable iff ({}) req |=> ack);'
        # At 32 bits ~rst is never 0 or 1. A comparison with X or another signal has no level.
        for condition in ('rst == off', "rst === 1'bx", '~rst != 0', '~rst == 1', 'rst > 0'):
            with self.subTest(condition=condition):
                self.inspect(f'{LOW} {check.format(condition)}')

    def test_reset_macro(self):
        self.inspect("""`define CHECK(name, prop, clock, reset) \\
    name: assert property (@(posedge clock) disable iff ((reset) !== '0) (prop));
  """ + LOW + """
  `CHECK(answered, req |=> ack, clk, !rst)""")
        source = f"""`define CHECK(name, prop, clock, reset) \\
  name: assert property (@(posedge clock) disable iff ((reset) !== '0) (prop));
module demo(input logic clk, rst, req, ack, output logic q);
  {LOW}
  `CHECK(answered, req |=> ack, clk, rst)
endmodule
"""
        result = self.check(0, '--profile', 'tb', '--check', RULE, self.write(source))
        finding, = result['findings']
        self.assertEqual(finding['ruleId'], RULE)
        self.assertEqual(finding['evidence'],
                         dict(reset='rst', activeLow=True, disabledWhen='1'))
        self.assertEqual(finding['location']['line'], 5)

    def test_named_property_and_default(self):
        # The condition is in the property. The related location is the assertion.
        self.inspect(f'{LOW} property p(x); @(posedge clk) disable iff (x) req |=> ack; '
                     'endproperty assert property (p(rst));', 'x')
        default = 'default clocking @(posedge clk); endclocking default disable iff (rst);'
        self.inspect(f'{default} {LOW} assert property (req |=> ack); '
                     'assert property (req |-> !q);', 'rst')
        self.inspect(f'{default} {LOW} assert property (disable iff (!rst) req |=> ack);')
        self.inspect(f'{default} {LOW}')


if __name__ == '__main__':
    unittest.main()
