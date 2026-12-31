# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""One inconsistent entry in an otherwise complete low-lane mask table."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-RTL-045'


def design(bits=3, *, reverse=False):
    width = 1 << bits
    rows = [f"    {bits}'d{i}: lanes = {width}'h{(1 << i) - 1:x};"
            for i in range(1, width)]
    if reverse:
        rows.reverse()
    return (f"module m(input logic [{bits-1}:0] count, output logic [{width-1}:0] lanes);\n"
            "  always_comb case (count)\n" + '\n'.join(rows) +
            "\n    default: lanes = '1;\n  endcase\nendmodule\n")


class TemplateMaskTest(CliTestCase):
    def inspect(self, src, *, hit=False, diagnostics=()):
        path = self.write(src)
        code = int(bool(diagnostics))
        self.assertCountEqual(ids(self.check(code, '--profile', 'rtl', path)), diagnostics)
        report = self.check(code, '--profile', 'rtl', '--check', RULE, path)
        self.assertCountEqual(ids(report), [*diagnostics, *([RULE] if hit else [])])
        if hit:
            f, = [x for x in report['findings'] if x['ruleId'] == RULE]
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
            return span(src.encode(), f['location']), f['evidence']

    def test_seven_bytes(self):
        src = design().replace("8'h7f", "8'hff").replace("'1;", "8'hff;")
        site, evidence = self.inspect(src, hit=True)
        self.assertEqual(site, "8'hff")
        self.assertEqual(evidence, dict(selector='count', mask='lanes', width=8,
                                        itemValue=7, expectedMask=127, actualMask=255))

    def test_wrong_positions_with_correct_popcount(self):
        src = design().replace("8'h7;", "8'hb;")
        site, evidence = self.inspect(src, hit=True)
        self.assertEqual(site, "8'hb")
        self.assertEqual(evidence['expectedMask'], 7)

    def test_width_and_order(self):
        for bits in range(2, 7):
            with self.subTest(bits=bits):
                width = 1 << bits
                src = design(bits, reverse=True)
                self.inspect(src)
                actual = (1 << width) - 1
                wrong = f"{width}'h{actual:x}"
                site, evidence = self.inspect(src.replace(f"{width}'h1;", wrong + ';'), hit=True)
                self.assertEqual(site, wrong)
                self.assertEqual(evidence['expectedMask'], 1)
                self.assertEqual(evidence['actualMask'], actual)

    def test_no_unique_exception(self):
        bad = design().replace("8'h7f", "8'h3f")
        for src in (bad.replace("8'h1;", "8'h2;"), bad.replace("8'h3;", "8'hxx;"),
                    bad.replace("3'd6: lanes = 8'h3f;", ""),
                    bad.replace("3'd6: lanes = 8'h3f;", "3'd0: lanes = 8'h3f;"),
                    bad.replace("default: lanes = '1;", "default: lanes = '0;"),
                    bad.replace('case (count)', 'casez (count)'),
                    bad.replace('[2:0] count', '[3:0] count'),
                    bad.replace("8'h3;", "{5'd0, count};")):
            with self.subTest(src=src):
                self.inspect(src)
        self.inspect(bad.replace("3'd2:", "3'd1:"), diagnostics=['slang/case-dup'])
        self.inspect(bad.replace("default: lanes = '1;", ""),
                     diagnostics=['slang/case-default', 'slang/inferred-latch'])


if __name__ == '__main__':
    unittest.main()
