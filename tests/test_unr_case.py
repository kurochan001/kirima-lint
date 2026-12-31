# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Case coverage under exact four-state matching and item-local bit facts."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

DEFAULT, BIT = 'KL-RTL-033', 'KL-RTL-034'
OPTIONS = ('--profile', 'rtl', '--check', DEFAULT, '--check', BIT)
FULL = "2'd0, 2'd1, 2'd2, 2'd3: hit <= 1'b0;"
BRANCH = "2'd2: if (q[0]) hit <= 1'b1; else hit <= 1'b0;"


def design(items, *, kind='logic [1:0]', keyword='case', default="default: hit <= 1'b1;"):
    return f"""module m(input logic clk, input logic [1:0] r, output logic hit);
  {kind} q;
  always @(posedge clk) {keyword} (q)
    {items}
    {default}
  endcase
endmodule
"""


class UnrCaseTest(CliTestCase):
    def inspect(self, src, expected=(), diagnostics=()):
        path = self.write(src)
        code = int(bool(diagnostics))
        self.assertEqual(ids(self.check(code, '--profile', 'rtl', path)), list(diagnostics))
        report = self.check(code, *OPTIONS, path)
        self.assertCountEqual(ids(report), [*expected, *diagnostics])
        actual = [f for f in report['findings'] if f['ruleId'] in (DEFAULT, BIT)]
        for f in actual:
            self.assertEqual(f['severity'], 'advice')
            self.assertTrue(f['relatedLocations'])
        return actual

    def test_exact_default(self):
        src = design(FULL)
        f, = self.inspect(src, [DEFAULT])
        self.assertEqual(span(src.encode(), f['location']), 'default')
        self.assertEqual(f['evidence'], dict(selector='q', width=2, binaryValues=4))
        self.assertIn('X', f['message'])
        self.assertIn('Z', f['message'])
        # A complete enum list need not exhaust all binary values.
        for width, expected in [(2, [DEFAULT]), (3, [])]:
            enum = design("A, B, C, D: hit <= 1'b0;",
                          kind=f'enum logic [{width - 1}:0] {{A,B,C,D}}')
            self.inspect(enum, expected)

    def test_default_controls(self):
        for src in (design(FULL.replace(", 2'd3", '')), design(FULL, kind='bit [1:0]'),
                    design(FULL, default='default: ;'), design(FULL, default='default: begin end'),
                    design(FULL.replace("2'd3", 'r')), design(FULL, keyword='casez'),
                    design(FULL, keyword='casex'), design(FULL).replace('case (q)', 'case (q) inside')):
            with self.subTest(src=src):
                self.inspect(src)
        self.inspect(design(FULL, default=''), diagnostics=['slang/case-default'])
        self.inspect(design(FULL.replace("2'd3", "2'd2")), diagnostics=['slang/case-dup'])
        self.inspect(design(FULL.replace("2'd3", "2'bxx")), diagnostics=['slang/case-not-wildcard'])

    def test_item_bit(self):
        for vector, test, index, value, missing in (
            ('logic [1:0]', 'q[0]', 0, 0, 'true'),
            ('logic [1:0]', '!q[0]', 0, 0, 'false'),
            ('logic [0:1]', 'q[0]', 0, 1, 'false'),
            ('logic [4:3]', 'q[3]', 3, 0, 'true'),
            ('bit [4:3]', 'q[4]', 4, 1, 'false'),
        ):
            with self.subTest(vector=vector, test=test):
                src = design(BRANCH.replace('q[0]', test), kind=vector)
                f, = self.inspect(src, [BIT])
                self.assertEqual(span(src.encode(), f['location']), test)
                self.assertEqual(f['evidence'], dict(selector='q', itemValue=2, index=index,
                                                     bitValue=value, unreachableBranch=missing))

    def test_item_controls(self):
        for src in (design(BRANCH.replace('q[0]', 'r[0]')),
                    design(BRANCH.replace('q[0]', 'q[r[0]]')),
                    design(BRANCH.replace('q[0]', 'q[0] || r[0]')),
                    design(BRANCH.replace("2'd2", "2'd2, 2'd3")),
                    design(BRANCH.replace("2'd2", 'r')),
                    design(BRANCH.replace(': if', ': begin q = r; if') + ' end'),
                    design(BRANCH, keyword='casez'), design(BRANCH, keyword='casex')):
            with self.subTest(src=src):
                self.inspect(src)

    def test_independent_rules(self):
        src = design(FULL.replace(", 2'd2", '') + '\n    ' + BRANCH)
        self.inspect(src, [DEFAULT, BIT])
        for rule in (DEFAULT, BIT):
            with self.subTest(rule=rule):
                report = self.check(0, '--profile', 'rtl', '--check', rule, 'input.sv')
                self.assertEqual(ids(report), [rule])
                ja = self.check(0, '--lang', 'ja', '--check', rule, 'input.sv')
                self.assertNotEqual(ja['findings'][0]['message'], report['findings'][0]['message'])
                self.assertEqual(ja['findings'][0]['evidence'], report['findings'][0]['evidence'])


if __name__ == '__main__':
    unittest.main()
