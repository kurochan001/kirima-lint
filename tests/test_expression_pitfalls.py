# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Array order, carry loss and signed distribution weights."""
import json
import unittest

from harness import CliTestCase, ids
from test_editor import span

ORDER, CONCAT = 'KL-RTL-031', 'KL-RTL-032'
DIST, SUM = 'KL-RAND-003', 'KL-RAND-004'

ARRAYS = '''module m(input wire [7:0] src [0:3], output logic [7:0] dst [3:0]);
  assign dst = src;
endmodule
'''
ADDER = '''module m(input logic [7:0] a, b, output logic [8:0] y);
  assign y = {a + b};
endmodule
'''
PACKET = '''module m;
  class packet;
    rand bit [3:0] a, b;
    constraint c { BODY }
  endclass
  packet p = new;
  initial if (!p.randomize()) $error;
endmodule
'''
WEIGHTS = PACKET.replace('BODY', "a dist { 1 := -32'sd1, 2 := 3 };")
TOTAL = PACKET.replace('BODY', "a + b == 4'd2;")


class ExpressionTest(CliTestCase):
    def test_constraint_predicates(self):
        for body in ("if (a + b == 4'd2) a == b;", "(a + b == 4'd2) -> a == b;"):
            with self.subTest(body=body):
                src = PACKET.replace('BODY', body)
                result = self.check(0, '--profile', 'tb', '--check', SUM, self.write(src))
                self.assertEqual(ids(result), [SUM])

    def test_reports(self):
        for rule, src, token, links in [
                (ORDER, ARRAYS, 'src', ['src', 'dst']),
                (CONCAT, ADDER, '{a + b}', ['+', 'y']),
                (DIST, WEIGHTS, "-32'sd1", ['a']),
                (SUM, TOTAL, '+', ['==', 'a', 'b'])]:
            with self.subTest(rule=rule):
                profile = 'rtl' if rule in (ORDER, CONCAT) else 'tb'
                path = self.write(src)
                code = int(rule == CONCAT)
                base = self.check(code, '--profile', profile, path)
                self.assertEqual(ids(base), ['slang/width-expand'] if code else [])
                args = ('--profile', profile, '--check', rule, path)
                en, = self.check(code, *args)['findings']
                ja, = self.check(code, '--lang', 'ja', *args)['findings']
                self.assertEqual(en['ruleId'], rule)
                self.assertEqual(en['severity'], 'warning' if code else 'advice')
                self.assertNotEqual(ja['message'], en['message'])
                for key in ('location', 'fingerprint', 'evidence', 'ruleId', 'severity'):
                    self.assertEqual(ja[key], en[key])
                self.assertEqual(span(src.encode(), en['location']), token)
                self.assertEqual([span(src.encode(), loc) for loc in en['relatedLocations']], links)
                if code:
                    original, = en['originalDiagnostics']
                    self.assertEqual(original['id'], 'width-expand')
                    self.assertEqual(original['message'], base['findings'][0]['message'])
                other = 'tb' if profile == 'rtl' else 'rtl'
                self.check(2, '--profile', other, '--check', rule, path)

    def inspect(self, src, rule):
        profile = 'rtl' if rule in (ORDER, CONCAT) else 'tb'
        p = self.invoke('--format', 'json', '--profile', profile, '--check', rule, self.write(src))
        self.assertIn(p.returncode, (0, 1), p.stdout)
        result = json.loads(p.stdout)
        self.assertTrue(result['complete'])
        return [f for f in result['findings'] if f['ruleId'] == rule]

    def test_array_mapping(self):
        src = ARRAYS.replace('[3:0]', '[2:-1]')
        f, = self.inspect(src, ORDER)
        self.assertIn('dst[2] ← src[0]', f['message'])
        self.assertIn('dst[-1] ← src[3]', f['message'])
        self.assertEqual(f['evidence'], dict(source='src', sourceRange=[0, 3],
                                             target='dst', targetRange=[2, -1]))
        for src in (ARRAYS.replace('[3:0]', '[1:4]'),
                    ARRAYS.replace('= src;', '= src[0:3];'),
                    ARRAYS.replace('dst = src;', 'dst[2] = src[2];'),
                    'module m; int a [0:3], b[]; initial b = a; endmodule',
                    'module m(input logic [0:7] a, output logic [7:0] y); assign y = a; endmodule'):
            with self.subTest(src=src):
                self.assertFalse(self.inspect(src, ORDER))

    def test_carry(self):
        f, = self.inspect(ADDER, CONCAT)
        self.assertEqual(f['evidence'], dict(fromWidth=8, toWidth=9, leftWidth=8, rightWidth=8,
                                             sumWidth=8, requiredWidth=9))
        for src in (ADDER.replace('[8:0]', '[7:0]'),
                    ADDER.replace('a + b', 'a ^ b'),
                    ADDER.replace('{a + b}', 'a + b'),
                    ADDER.replace('{a + b}', "{1'b0, a + b}"),
                    ADDER.replace('a + b', "9'(a) + b"),
                    ADDER.replace('logic [7:0]', 'logic signed [7:0]')):
            with self.subTest(src=src):
                self.assertFalse(self.inspect(src, CONCAT))

    def test_weights(self):
        src = PACKET.replace('BODY', "a dist { [0:3] :/ -8'sd2, 4 := W, 5 := 1, 6 := -1 };")
        src = src.replace('class packet;', 'class packet; localparam int W = 1 - 4;')
        findings = self.inspect(src, DIST)
        self.assertEqual([f['evidence'] for f in findings], [
            dict(operator=':/', width=8, unsignedValue='254'),
            dict(operator=':=', width=32, unsignedValue='4294967293'),
            dict(operator=':=', width=32, unsignedValue='4294967295')])
        for weight in ('0', '7', 'w', "-8'd1"):
            with self.subTest(weight=weight):
                src = WEIGHTS.replace("-32'sd1", weight).replace(
                    'class packet;', 'class packet; int w = -1;')
                self.assertFalse(self.inspect(src, DIST))
        for weight in ("8'sbx", "8'sbz"):
            with self.subTest(weight=weight):
                src = WEIGHTS.replace("-32'sd1", weight)
                r = self.check(2, '--profile', 'tb', '--check', DIST, self.write(src))
                self.assertEqual(ids(r), ['slang/UnknownConstraintLiteral'])
        wide = WEIGHTS.replace("-32'sd1", "-80'sd1")
        f, = self.inspect(wide, DIST)
        self.assertEqual(f['evidence']['unsignedValue'], str(2**80 - 1))
        default = WEIGHTS.replace("1 := -32'sd1, 2 := 3", "1 := 3, default :/ -1")
        f, = self.inspect(default, DIST)
        self.assertEqual(f['evidence']['operator'], ':/')

    def test_constraint_arithmetic(self):
        f, = self.inspect(TOTAL, SUM)
        self.assertEqual(f['evidence'], dict(leftWidth=4, rightWidth=4, sumWidth=4,
                                             requiredWidth=5, operator='==', side='left'))
        inline = PACKET.replace('constraint c { BODY }', '').replace(
            'p.randomize()', "p.randomize() with { 4'd2 < a + b; }")
        f, = self.inspect(inline, SUM)
        self.assertEqual(f['evidence']['side'], 'right')
        self.assertEqual(f['evidence']['operator'], '<')
        for body in ("a + b == 5'd2;", 'a + b == 2;', "a - b == 4'd2;",
                     "(a + b) % 4'd7 == 4'd2;", "5'(a) + b == 5'd2;"):
            with self.subTest(body=body):
                self.assertFalse(self.inspect(PACKET.replace('BODY', body), SUM))
        self.assertFalse(self.inspect(TOTAL.replace('bit [3:0]', 'bit signed [3:0]'), SUM))
        self.assertFalse(self.inspect(
            "module m(input bit [3:0] a, b); initial assert (a + b == 4'd2); endmodule", SUM))


if __name__ == '__main__':
    unittest.main()
