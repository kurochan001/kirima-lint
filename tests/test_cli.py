# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import json
import unittest

from harness import CASES, WITH_TIDY, CliTestCase, ids


class CliTest(CliTestCase):
    def test_prototype_cases(self):
        for case in json.loads((CASES / 'rules.json').read_text()):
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
                self.assertEqual(a['location'], dict(path='input.sv', line=line, column=col,
                                                     endLine=line, endColumn=col+len(case['token'])))
                self.assertEqual(b['location'], a['location'])
                self.assertEqual(b['evidence'], a['evidence'])
                self.assertNotEqual(b['message'], a['message'])
                self.assertTrue(a['relatedLocations'])
                self.assertEqual(a['severity'], 'warning')
                if case['id'] == 'KL-RTL-001':
                    self.assertEqual([d['id'] for d in a['originalDiagnostics']],
                                     ['unsigned-arith-shift'])
                    self.assertIn('signed', a['evidence']['sourceType'])
                if case['id'] == 'KL-RAND-002':
                    self.assertCountEqual([d['id'] for d in a['originalDiagnostics']],
                                          ['randomize-var-shadow'] * 2 + ['tautological-self-compare'])
                    self.assertCountEqual([loc['line'] for loc in a['relatedLocations']], [3, 7, 8, 8])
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
        self.assertEqual(raw['location']['column'], len('    /* 値 */ if ('.encode()) + 1)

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

    def test_overrides_must_reach_value_parameters(self):
        path = self.write("""module top #(parameter int W=4, parameter type T=int,
                                        localparam int FIXED=4)
          (input logic [W-1:0] x, output logic [3:0] y);
          assign y=x;
        endmodule""")
        for bad in ('MISS=8', 'w=8', 'FIXED=8', 'T=8'):
            with self.subTest(bad=bad):
                r = self.check(2, '--lang', 'ja', '-G', bad, path)
                self.assertIn('KL-ELAB', ids(r))
                self.assertIn(bad.split('=')[0], r['findings'][0]['message'])
                self.assertEqual(r['checks']['compilation'], 'failed')
                self.assertEqual(r['checks']['analysis'], 'skipped')
                self.assertEqual(r['checks']['rules'], 'skipped')
        self.check(0, '-GW=4', path)
        for flag in ('-GW=2+6', '-Gtop.W=8'):
            r = self.check(1, flag, path)
            self.assertEqual(ids(r), ['slang/width-trunc'])
            self.assertEqual(r['findings'][0]['evidence']['fromWidth'], 8)
        self.assertIn('KL-ELAB', ids(self.check(2, '-Gtop.W=8', '-GW=4', path)))
        self.assertIn('KL-INPUT', ids(self.check(2, '-GW=4', '-GW=8', path)))

    def test_override_scope(self):
        body = ('module selected(a,b); parameter W=4; input [W-1:0] a; '
                'output [3:0] b; assign b=a; endmodule\n')
        path = self.write(body + 'module other; endmodule')
        self.assertEqual(ids(self.check(1, '-GW=8', path)), ['slang/width-trunc'])
        self.check(2, '--top', 'other', '-GW=8', path)
        self.write(body + 'module other; localparam W=4; endmodule')
        self.assertIn('KL-ELAB', ids(self.check(2, '-GW=8', path)))
        self.assertEqual(ids(self.check(1, '--top', 'selected', '-GW=8', path)),
                         ['slang/width-trunc'])
        self.write('module child #(parameter int W=4)(); endmodule\n'
                   'module top; child u(); endmodule')
        self.check(2, '-GW=8', path)
        self.check(0, '-Gtop.u.W=8', path)
        self.write('module top #(parameter int W, parameter string LABEL="")(); endmodule')
        self.check(0, '-GW=8', '-GLABEL="verified"', path)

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

    def test_effective_compilation_options(self):
        # Check semantic effects, not just the configuration echoed by the CLI.
        path = self.write("""module selected #(parameter int W=4)(input logic [W-1:0] data,
                                                       output logic [3:0] y);
  assign y = `DATA;
endmodule
module excluded(input logic en,d, output logic q);
  timeunit 1ns;
  timeprecision 1ps;
  always_comb if (en) q = d;
endmodule
""")
        args = (path, '--std', '1800-2017', '--timescale', '1ns/1ps', '-DDATA=data')
        self.assertTrue(self.check(0, *args, '--top', 'selected')['clean'])
        wide = self.check(1, *args, '--top', 'selected', '-GW=8')
        self.assertEqual(ids(wide), ['slang/width-trunc'])
        self.assertEqual(wide['findings'][0]['evidence']['fromWidth'], 8)
        self.assertEqual(ids(self.check(1, *args, '--top', 'excluded')), ['slang/inferred-latch'])
        self.assertEqual(self.check(2, *args, '--top', 'missing')['gate'], 'incomplete')

    def test_check_stages(self):
        src = self.write('module a(input logic en,d, output logic q); always_comb if (en) q=d; endmodule')
        r = self.check(1, src)
        self.assertEqual(ids(r), ['slang/inferred-latch'])
        self.assertEqual(r['findings'][0]['evidence']['stage'], 'analysis')
        self.assertEqual(r['checks']['analysis'], 'complete')
        src = self.write('module a(input en,d, output q); assign q=en & d; endmodule')
        self.assertTrue(self.check(0, '--std', '1364-2005', src)['clean'])

    def test_timescale(self):
        path = self.write('module m; timeunit 1ps; timeprecision 1ps; endmodule\nmodule n; endmodule')
        self.assertIn('slang/MissingTimeScale', ids(self.check(2, path)))
        for args in [('--timescale', '1ns/1ps'), ('--timescale=1ns/1ps',)]:
            r = self.check(0, *args, path)
            self.assertEqual(r['configuration']['timescale'], '1ns/1ps')
        for scale in ['1ps/1ns', '3ns/1ps', '1ps', '']:
            self.check(2, '--timescale=' + scale, path)

    def test_external_scope(self):
        body = 'module m(input logic [3:0] x,output logic [1:0] y); assign y=x; endmodule'
        a = self.write(body, 'vendor/lib/a.sv')
        b = self.write(body.replace('module m', 'module n'), 'vendor2/b.sv')
        args = ('--external-dir', 'vendor', a, b)
        r = self.check(1, *args)
        self.assertEqual(r['counts'], {'project': 1, 'external': 1})
        self.assertEqual([f['scope'] for f in r['findings']], ['external', 'project'])
        self.assertEqual(self.invoke(*args).stdout.count('[external]'), 1)
        self.assertEqual(self.check(1, a, b)['counts']['external'], 0)
        self.check(2, '--external-dir', 'not-found', a)
        self.write('module bad(', a)
        r = self.check(2, *args)
        self.assertIn('external', [f['scope'] for f in r['findings'] if f['severity'] == 'error'])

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
