# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""End-to-end CLI and report contract tests. No network access required."""
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    from jsonschema import Draft202012Validator
except ImportError:
    Draft202012Validator = None

ROOT = Path(__file__).resolve().parents[1]
CASES = ROOT / 'tests/cases'
CLI = Path(os.environ.get('KL_BIN', ROOT / 'build/kirima-lint')).resolve()
WITH_TIDY = os.environ.get('KL_TIDY', '1') == '1'
SCHEMA = json.loads((ROOT / 'schemas/report.schema.json').read_text())
if Draft202012Validator:
    Draft202012Validator.check_schema(SCHEMA)
    VALIDATOR = Draft202012Validator(SCHEMA)


def ids(result):
    return [f['ruleId'] for f in result['findings']]


class CliTest(unittest.TestCase):
    def setUp(self):
        working = tempfile.TemporaryDirectory()
        self.addCleanup(working.cleanup)
        self.work = Path(working.name)

    def write(self, body, name='input.sv'):
        f = self.work / name
        f.parent.mkdir(exist_ok=True, parents=True)
        f.write_text(body, encoding='utf-8')
        return name

    def invoke(self, *args):
        return subprocess.run([CLI, *args], cwd=self.work, stdin=subprocess.DEVNULL,
                              capture_output=True, text=True, timeout=15)

    def check(self, code, *args):
        p = self.invoke(*args, '--format', 'json')
        self.assertEqual(p.returncode, code, (p.stdout, p.stderr))
        self.assertEqual(p.stderr, '')
        obj = json.loads(p.stdout)
        if Draft202012Validator:
            VALIDATOR.validate(obj)
        self.assertEqual(obj['schema'], 'kirima-lint.report/1')
        self.assertEqual(obj['exitCode'], code)
        self.assertEqual(obj['complete'], code < 2)
        self.assertEqual(obj['clean'], code < 2 and not obj['findings'])
        self.assertEqual(obj['gate'], 'fail' if code else 'pass')
        return obj

    def test_prototype_cases(self):
        for case in json.loads((CASES / 'rules.json').read_text())[:2]:
            body = (CASES / case['file']).read_text()
            args = ('--profile', case['profile'], self.write(body))
            line, col = next((n, line.index(case['token']) + 1)
                             for n, line in enumerate(body.splitlines(), 1)
                             if case['token'] in line)
            with self.subTest(case=case['id']):
                en = self.check(1, *args)
                ja = self.check(1, *args, '--lang', 'ja')
                self.assertEqual(ids(en), [case['id']])
                self.assertEqual(ids(ja), ids(en))
                a, b = en['findings'][0], ja['findings'][0]
                self.assertEqual(a['location'], dict(path='input.sv', line=line, column=col))
                self.assertEqual(b['location'], a['location'])
                self.assertEqual(b['evidence'], a['evidence'])
                self.assertNotEqual(b['message'], a['message'])
                self.assertTrue(a['relatedLocations'])
                self.assertEqual(a['severity'], 'warning')
                if case['id'] == 'KL-RTL-001':
                    self.assertEqual([d['id'] for d in a['originalDiagnostics']],
                                     ['unsigned-arith-shift'])
                    self.assertIn('signed', a['evidence']['sourceType'])
                self.assertIn(case['id'], self.invoke(*args).stdout)
            for old, new in case['controls']:
                with self.subTest(change=new):
                    self.assertEqual(body.count(old), 1)
                    self.write(body.replace(old, new))
                    # The cast fixes the shift. Its result is still assigned to an unsigned output.
                    extra = ['slang/sign-conversion'] if new == '$signed(sample[7:0])' else []
                    self.assertEqual(ids(self.check(int(bool(extra)), *args)), extra)

    def test_profile_scope(self):
        for profile in ['rtl', 'mixed']:
            result = self.check(0, '--profile', profile, CASES / 'compare.sv')
            self.assertEqual(ids(result), [])
        obj = self.check(1, '--profile', 'tb', CASES / 'shift.sv')
        self.assertEqual(ids(obj), ['slang/unsigned-arith-shift'])

    def test_macro_and_byte_positions(self):
        self.write('''`define TEST(x,y) if ((x) != (y)) $fatal(1);
module tb;
  logic v;
  initial begin
    v = 1'bx;
    `TEST(v, 1'b0)
    /* 値 */ if (v != 0) $error("bad");
  end
endmodule
''')
        result = self.check(1, '--profile', 'tb', 'input.sv')
        self.assertEqual(ids(result), ['KL-TB-001'] * 2)
        macro, raw = result['findings']
        self.assertEqual(macro['location']['line'], 6)
        self.assertEqual(macro['relatedLocations'][0]['line'], 1)
        self.assertEqual(raw['location']['column'], len('    /* 値 */ if (v '.encode()) + 1)

    def test_incomplete(self):
        good = self.write('module top; endmodule')
        invalid = self.write('module broken( endmodule', 'wrong.sv')
        for args in [(), ('missing.sv',), ('--profile', 'unknown', good), (invalid,),
                     ('--bad-option',), ('--top', 'missing', good), ('-f', 'missing.f'),
                     ('-I', 'missing_dir', good), ('--std', 'v1', good), ('-Ginvalid', good)]:
            with self.subTest(args=args):
                r = self.check(2, *args)
                self.assertIn('error', [f['severity'] for f in r['findings']])
                self.assertEqual(r['checks']['analysis'], 'skipped')
        self.assertIn('slang/InvalidTopModule', ids(self.check(2, '--top', 'missing', good)))

    def test_lists(self):
        self.write('''`include "defs.svh"
module test #(parameter int WIDTH=8) (input logic [WIDTH-1:0] a, output logic [`W-1:0] y);
  assign y = `INPUT;
endmodule
''', 'dir/a file.sv')
        self.write('`define INPUT a\n', 'dir/inc/defs.svh')
        self.write('+incdir+inc +define+W=8 // configuration\n"a file.sv"\n', 'dir/input.f')
        self.write('# top\n-f dir/input.f\n', 'top.f')
        for args in [('-f', 'top.f'), ('--single-unit', '-Idir/inc', '-D', 'W=8', 'dir/a file.sv')]:
            self.assertTrue(self.check(0, *args, '--top', 'test')['clean'])
            self.assertEqual(ids(self.check(1, *args, '-GWIDTH=10')), ['slang/width-trunc'])
        for bad in ['-f top.f', '"missing end', '--help', '+incdir+', '-f absent.f']:
            with self.subTest(bad=bad):
                self.write(bad, 'dir/input.f')
                self.check(2, '-f', 'top.f')

    def test_check_stages(self):
        src = self.write('module a(input logic en,d, output logic q); always_comb if (en) q=d; endmodule')
        r = self.check(1, src)
        self.assertEqual(ids(r), ['slang/inferred-latch'])
        self.assertEqual(r['findings'][0]['evidence']['stage'], 'analysis')
        self.assertEqual(r['checks']['analysis'], 'complete')
        src = self.write('module a(input en,d, output q); assign q=en & d; endmodule')
        self.assertTrue(self.check(0, '--std', '1364-2005', src)['clean'])

    def test_tidy(self):
        src = self.write('''module test(input logic sel, output logic y);
  always_comb casex(sel)
    1'b1: y = 0;
    default: y = 1;
  endcase
endmodule''')
        self.assertTrue(self.check(0, src)['clean'])
        r = self.check(3, '--tidy', 'MissingCheck', src)
        self.assertEqual(ids(r), ['KL-TIDY'])
        self.assertEqual(r['checks']['tidy'], 'failed')
        if WITH_TIDY:
            r = self.check(0, '--tidy', 'NoCaseX', src)
            self.assertEqual(ids(r), ['slang-tidy/NoCaseX'])
            self.assertFalse(r['clean'])
            self.assertEqual(r['findings'][0]['severity'], 'advice')
        else:
            self.check(3, '--tidy', 'NoCaseX', src)


if __name__ == '__main__':
    unittest.main()
