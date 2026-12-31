# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check for carry loss before widening and high impedance lost in two-state storage."""
import json
import unittest

from harness import CliTestCase, ids
from test_editor import span

CARRY, RELEASE = 'KL-RTL-053', 'KL-RTL-054'
ADDER = """module demo(input logic clk, input logic [7:0] a, b, output logic [8:0] sum);
  logic [7:0] low;
  always_ff @(posedge clk) low <= a + b;
  assign sum = 9'(low);
endmodule
"""
WIDE = """module demo(input logic clk, input logic [7:0] a, b, output logic [8:0] sum);
  always_ff @(posedge clk) sum <= a + b;
endmodule
"""
TRI = """module demo(input logic enable, data, output bit drive);
  assign drive = enable ? data : 1'bz;
endmodule
"""
WIRE = TRI.replace('output bit', 'output wire')


class VerificationArithTest(CliTestCase):
    def inspect(self, src, *rules):
        args = ['--profile', 'rtl', '--format', 'json']
        for rule in rules or (CARRY, RELEASE):
            args.extend(['--check', rule])
        proc = self.invoke(*args, self.write(src))
        self.assertIn(proc.returncode, (0, 1), proc.stdout)
        report = json.loads(proc.stdout)
        self.assertTrue(report['complete'])
        return [f for f in report['findings'] if f['ruleId'] in (CARRY, RELEASE)]

    def test_reports(self):
        for src, rule, token, links, evidence in (
            (ADDER, CARRY, "9'(low)", ['+', 'low'],
             dict(intermediate='low', target='sum', fromWidth=8, toWidth=9, requiredWidth=9)),
            (TRI, RELEASE, "1'bz", ['drive', '?'],
             dict(target='drive', width=1, highImpedanceBranch='false')),
        ):
            with self.subTest(rule=rule):
                path = self.write(src)
                self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
                args = ('--profile', 'rtl', '--check', rule, path)
                en, = self.check(0, *args)['findings']
                ja, = self.check(0, '--lang', 'ja', *args)['findings']
                self.assertEqual(en['ruleId'], rule)
                self.assertEqual(en['severity'], 'advice')
                self.assertEqual(en['evidence'], evidence)
                self.assertEqual(span(src.encode(), en['location']), token)
                self.assertEqual([span(src.encode(), loc) for loc in en['relatedLocations']], links)
                self.assertNotEqual(en['message'], ja['message'])
                for key in ('evidence', 'location', 'fingerprint'):
                    self.assertEqual(en[key], ja[key])
                self.assertFalse(self.inspect(src, RELEASE if rule == CARRY else CARRY))

    def test_implicit_extension_preserves_slang_warning(self):
        path = self.write(ADDER.replace("9'(low)", 'low'))
        self.assertEqual(ids(self.check(1, '--profile', 'rtl', path)), ['slang/width-expand'])
        item, = self.check(1, '--profile', 'rtl', '--check', CARRY, path)['findings']
        self.assertEqual(item['ruleId'], CARRY)
        self.assertEqual(item['severity'], 'warning')
        self.assertEqual(item['originalDiagnostics'][0]['id'], 'width-expand')

    def test_combinational_addition(self):
        for driver in ['wire [7:0] low = a + b;', 'logic [7:0] low; assign low = a + b;',
                       'logic [7:0] low; always_comb low = a + b;']:
            with self.subTest(driver=driver):
                src = f"""module m(input wire [7:0] a,b, output wire [8:0] total);
  {driver}
  assign total = 9'(low);
endmodule"""
                f, = self.inspect(src)
                self.assertEqual(f['evidence']['intermediate'], 'low')
                self.assertEqual(f['evidence']['target'], 'total')

    def test_carry_controls(self):
        for src in (WIDE, ADDER.replace('a + b', 'a ^ b'), ADDER.replace('a + b', 'low + b'),
                    ADDER.replace('a + b', "a + 8'd1"), ADDER.replace('a + b', 'a[6:0] + b[6:0]'),
                    ADDER.replace('a + b', "9'(a) + b"),
                    ADDER.replace('input logic [', 'input logic signed ['),
                    ADDER.replace("9'(low)", "{1'b0, low}"),
                    ADDER.replace("9'(low)", 'low').replace('[8:0]', '[7:0]'),
                    ADDER.replace('low <= a + b;', 'begin low <= a + b; low <= a; end')):
            with self.subTest(src=src):
                self.assertFalse(self.inspect(src))

    def test_other_writes_to_intermediate(self):
        for stmt in ('low++;', 'low[0] = 0;', "{low[7:4], low[3:0]} = b;"):
            with self.subTest(stmt=stmt):
                src = ADDER.replace('always_ff @(posedge clk) low <= a + b;',
                                    f'always_comb begin low = a + b; {stmt} end')
                self.assertFalse(self.inspect(src))
        self.assertFalse(self.inspect(ADDER.replace('always_ff', 'initial force low = 0; always')))

    def test_z_branch(self):
        for expr, literal in (("enable ? 'z : data", "'z"), ("enable ? 1'b0 : 1'bZ", "1'bZ"),
                              ("enable ? data : 1'b?", "1'b?")):
            with self.subTest(expr=expr):
                src = TRI.replace("enable ? data : 1'bz", expr)
                f, = self.inspect(src)
                self.assertEqual(span(src.encode(), f['location']), literal)
        src = """module m(input logic oe, input logic [7:0] d, output bit [7:0] bus);
  always_comb bus = oe ? 8'hzz : d;
endmodule"""
        f, = self.inspect(src)
        self.assertEqual(f['evidence'], dict(target='bus', width=8, highImpedanceBranch='true'))

    def test_declaration_initializer(self):
        src = "module m(input wire en, d); bit drive = en ? d : 1'bz; endmodule"
        f, = self.inspect(src)
        self.assertEqual(f['ruleId'], RELEASE)
        self.assertFalse(self.inspect(src.replace('bit drive', 'logic drive')))

    def test_release_controls(self):
        for src in (WIRE, TRI.replace('output bit', 'output logic'),
                    TRI.replace("1'bz", "1'bx"), TRI.replace("1'bz", "1'b0"),
                    TRI.replace('enable ?', "1'b1 ?"), TRI.replace('enable ?', "1'bx ?"),
                    TRI.replace("enable ? data : 1'bz", "bit'(enable ? data : 1'bz)"),
                    TRI.replace("1'bz", "bit'(1'bz)")):
            with self.subTest(src=src):
                self.assertFalse(self.inspect(src))


if __name__ == '__main__':
    unittest.main()
