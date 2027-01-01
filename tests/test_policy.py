# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import json
import unittest
from harness import CASES, ROOT, CliTestCase, Draft202012Validator, ids

BODY = (CASES / 'compare.sv').read_text()
OPTIONS = ('--profile', 'tb', 'input.sv')


class PolicyTest(CliTestCase):
    def validate(self, data):
        if Draft202012Validator:
            schema = json.loads((ROOT / 'schemas/policy.schema.json').read_text())
            Draft202012Validator.check_schema(schema)
            Draft202012Validator(schema).validate(data)

    def baseline(self, src=BODY, *args):
        self.write(src)
        result = self.invoke(*OPTIONS, *args, '--format', 'baseline')
        self.assertEqual(result.returncode, 1, result)
        self.assertEqual(result.stderr, '')
        doc = json.loads(result.stdout)
        self.validate(doc)
        self.assertEqual(doc['schema'], 'kirima-lint.baseline/1')
        self.write(result.stdout, 'known.json')
        return doc['entries']

    def waiver(self, entry, expires='9999-12-31'):
        item = dict(entry, expires=expires, reviewer='RTL team', reason='Reviewed test case')
        doc = dict(schema='kirima-lint.waivers/1', entries=[item])
        self.validate(doc)
        self.write(json.dumps(doc), 'waivers.json')
        return item

    def test_debt_not_clean(self):
        for case in ['shadow.sv', 'compare.sv', 'stimulus.sv']:
            with self.subTest(case=case):
                body = (CASES / case).read_text()
                entry, = self.baseline(body)
                self.assertEqual(set(entry), {'ruleId', 'fingerprint'})
                self.write('// moved\n\n' + '\n'.join('  ' + s for s in body.splitlines()) + '\n')
                args = (*OPTIONS, '--baseline', 'known.json', '--lang', 'ja')
                result = self.check(0, *args)
                self.assertFalse(result['clean'])
                finding, = result['findings']
                self.assertEqual(finding['status'], 'known-debt')
                self.assertEqual(finding['fingerprint'], entry['fingerprint'])
                self.assertIn('(known-debt)', self.invoke(*args).stdout)
                self.assertEqual(result['policyNotes'], [])

    def test_changed_or_missing(self):
        self.baseline()
        args = (*OPTIONS, '--baseline', 'known.json')
        for extra in [('--top', 'compare'), ('--single-unit',), ('-DNEW',),
                      ('--std', '1800-2017')]:
            r = self.check(1, *args, *extra)
            self.assertEqual(r['findings'][0]['status'], 'new')
            self.assertEqual(r['policyNotes'][0]['kind'], 'unmatched')
        self.write(BODY.replace('got != exp', 'exp != got'))
        self.assertEqual(self.check(1, *args)['findings'][0]['status'], 'new')
        self.write(BODY.replace('!=', '!=='))
        r = self.check(0, *args)
        self.assertTrue(r['clean'])
        self.assertEqual(r['policyNotes'][0]['kind'], 'unmatched')

    def test_separate_sites_and_ambiguity(self):
        line = next(line for line in BODY.splitlines() if '!=' in line)
        entries = self.baseline(BODY.replace(line, line * 2))
        self.assertEqual(len(entries), 2)
        self.assertNotEqual(entries[0]['fingerprint'], entries[1]['fingerprint'])
        args = (*OPTIONS, '--baseline', 'known.json')
        self.assertEqual(ids(self.check(0, *args)), ['KL-TB-001'] * 2)
        self.baseline()
        self.write(BODY.replace(line, line + '\n' + line))
        r = self.check(1, *args)
        self.assertEqual([f['status'] for f in r['findings']], ['new', 'new'])
        self.assertEqual(r['policyNotes'][0]['kind'], 'ambiguous')
        self.assertEqual(self.baseline(BODY.replace(line, line + '\n' + line)), [])

    def test_distinct_task_owners(self):
        head = 'module m; logic got, exp;\n'
        line = '    if (got != exp) $error;\n'

        def task(name):
            return '  task automatic ' + name + ';\n' + line + '  endtask\n'

        def example(*names):
            return head + ''.join(map(task, names)) + 'endmodule\n'

        a, b = self.baseline(example('one', 'two'))
        self.assertNotEqual(a['fingerprint'], b['fingerprint'])
        self.write(example('two', 'one'))
        args = (*OPTIONS, '--baseline', 'known.json')
        moved = self.check(0, *args)
        self.assertEqual([f['status'] for f in moved['findings']], ['known-debt'] * 2)
        self.write(example('two', 'three'))
        changed = self.check(1, *args)
        self.assertEqual([f['status'] for f in changed['findings']], ['known-debt', 'new'])
        self.assertEqual(changed['policyNotes'][0]['kind'], 'unmatched')
        # Identical statements inside one task still cannot be matched individually.
        self.assertEqual(self.baseline(example('one').replace(line, line * 2)), [])

    def test_class_owners_ignore_lines(self):
        def example(name):
            return f'''class {name};
  logic got, exp;
  function void compare();
    if (got != exp) $error;
  endfunction
endclass
'''
        top = 'module top; endmodule\n'
        pair = example('packet') + example('header')
        self.assertEqual(len(self.baseline(pair + top)), 2)
        self.write('// moved\n' + example('header') + example('packet') + top)
        self.assertEqual(self.check(0, *OPTIONS, '--baseline', 'known.json')['policyNotes'], [])
        self.write(example('header') + example('trailer') + top)
        r = self.check(1, *OPTIONS, '--baseline', 'known.json')
        self.assertEqual([f['status'] for f in r['findings']], ['known-debt', 'new'])

    def test_new_warning_next_to_debt(self):
        self.baseline()
        line = next(line for line in BODY.splitlines() if '!=' in line)
        self.write(BODY.replace(line, line + '\n' + line.replace('got != exp', 'exp != got')))
        result = self.check(1, *OPTIONS, '--baseline', 'known.json')
        self.assertEqual([f['status'] for f in result['findings']], ['known-debt', 'new'])
        self.assertEqual(result['policyNotes'], [])

    def test_instance_changes(self):
        rtl = (CASES / 'shift.sv').read_text()
        top = ('module top(input logic signed [15:0] x, output logic [7:0] y, z);\n'
               'shift s1(x,y), s2(x,z); endmodule\n')
        self.write(rtl + top)
        p = self.invoke('input.sv', '--format', 'baseline')
        self.assertEqual(p.returncode, 1, p)
        self.write(p.stdout, 'base')
        args = ('input.sv', '--baseline', 'base')
        finding, = self.check(0, *args)['findings']
        self.assertCountEqual(finding['instances'], ['top.s1', 'top.s2'])
        self.write(rtl + top.replace('s2', 's3'))
        self.assertEqual(self.check(1, *args)['findings'][0]['status'], 'new')

    def test_same_instance_in_every_run(self):
        # slang visits these in address order, which changes between runs.
        ref = """module m(ref logic [3:0] a); always_comb a[3] = 1; always_comb a = 1; endmodule
module top; logic [3:0] b; m u(b); endmodule"""
        sizes = """module m #(parameter W = 4)(input logic clk, x, input logic [W-1:0] d);
  BODY
endmodule
module top(input logic clk, x, input logic [3:0] p, input logic [7:0] q);
  m #(4) u4(clk, x, p); m #(8) u8(clk, x, q);
endmodule"""
        for src, rule, instance in [
                (ref, 'multiple-always-assigns', 'top.u'),
                (sizes.replace('BODY', 'logic [W-1:0] a; assign a = d; assign a[W-1] = 1;'),
                 'multiple-cont-assigns', 'top.u4'),
                (sizes.replace('BODY', 'default disable iff (x && !x);\n'
                                       '  assert property (@(posedge clk) d[0]);'),
                 'tautological-negation-compare', 'top.u4')]:
            with self.subTest(rule=rule):
                path = self.write(src)
                runs = [self.check(1, path)['findings'] for _ in range(12)]
                f, = [f for f in runs[0] if f['ruleId'] == 'slang/' + rule]
                self.assertEqual(f['evidence']['instance'], instance)
                self.assertTrue(all(run == runs[0] for run in runs))

    def test_macro_changes(self):
        src = ('`define CHECK(x,y) if ((x) != (y)) $error("bad");\n'
               'module m; logic a,b; initial `CHECK(a,b) endmodule\n')
        self.baseline(src)
        args = (*OPTIONS, '--baseline', 'known.json')
        self.write('\n' + src)
        self.check(0, *args)
        self.write(src.replace('$error("bad")', '$fatal(1)'))
        self.check(1, *args)
        self.write(src.replace('CHECK(a,b)', 'CHECK(b,a)'))
        self.check(1, *args)

    def test_multiline_changes_require_another_review(self):
        header = 'module t(input logic got, input logic [7:0] exp);\n'
        for src in [
                header + 'initial if (got !=\n            exp[0]) $error;\nendmodule\n',
                '`define CHECK(a,b) if (a != b) $error;\n' + header +
                'initial `CHECK(got,\n               exp[0])\nendmodule\n']:
            with self.subTest(source=src):
                entry, = self.baseline(src)
                self.waiver(entry)
                flags = (*OPTIONS, '--waivers', 'waivers.json')
                self.write('\n' + src)
                self.assertEqual(self.check(0, *flags)['findings'][0]['status'], 'waived')
                self.write(src.replace('exp[0]', 'exp[1]'))
                r = self.check(1, *flags)
                self.assertEqual(r['findings'][0]['status'], 'new')
                self.assertEqual(r['policyNotes'][0]['kind'], 'unused')

    def test_expiry_and_unused(self):
        entry, = self.baseline()
        waiver = self.waiver(entry)
        args = (*OPTIONS, '--waivers', 'waivers.json')
        f, = self.check(0, *args)['findings']
        self.assertEqual(f['status'], 'waived')
        self.assertEqual(f['waiver'], waiver)
        self.assertIn('(waived)', self.invoke(*args).stdout)
        self.waiver(entry, '2000-02-29')
        r = self.check(1, *args)
        self.assertEqual(r['policyNotes'][0]['kind'], 'expired')
        self.assertEqual(r['findings'][0]['status'], 'new')
        self.waiver(entry)
        self.write(BODY.replace('!=', '!=='))
        self.assertEqual(self.check(0, *args)['policyNotes'][0]['kind'], 'unused')

    def test_malformed_policy(self):
        entry, = self.baseline()
        waiver = self.waiver(entry)
        args = (*OPTIONS, '--waivers', 'waivers.json')
        for change in [dict(reason=' \t'), dict(reviewer=''), dict(expires='2026-02-29'),
                       dict(expires='2028-1-01'), dict(extra='bad'), dict(ruleId=3),
                       dict(fingerprint='*')]:
            self.write(json.dumps(dict(schema='kirima-lint.waivers/1',
                                       entries=[dict(waiver, **change)])), 'waivers.json')
            self.assertIn('KL-POLICY', ids(self.check(2, *args)))
        self.waiver(entry)
        self.check(2, *args, '--baseline', 'known.json')
        self.check(2, *args, '--waivers', 'waivers.json')
        self.check(2, *OPTIONS, '--baseline', 'missing')
        self.check(2, *OPTIONS, '--baseline', 'waivers.json')
        for doc in ['{', '{}', 'null', '[]', '{"schema":"kirima-lint.baseline/2","entries":[]}',
                    '{"schema":"kirima-lint.baseline/1","entries":[],"entries":[]}',
                    json.dumps(dict(schema='kirima-lint.baseline/1', entries=[entry, entry]))]:
            self.write(doc, 'broken')
            self.check(2, *OPTIONS, '--baseline', 'broken')

    def test_cast_outcomes(self):
        src = """module m;
        class c; endclass class a; endclass class b; endclass
        class helper #(type T=c);
          function void cast(T src);
            c dest;
            if ($cast(dest,src)) $display("ok");
          endfunction
        endclass
        helper#(c) ok; helper#(a) u;
        endmodule"""
        entries = self.baseline(src)
        self.assertEqual(len(entries), 2)
        args = (*OPTIONS, '--baseline', 'known.json')
        fs = self.check(0, *args)['findings']
        self.assertEqual({f['evidence']['outcome'] for f in fs}, {'succeed', 'fail'})
        self.assertTrue(all(f['originalDiagnostics'] for f in fs))
        self.write(src.replace('helper#(a)', 'helper#(b)'))
        fs = self.check(1, *args)['findings']
        self.assertEqual({f['evidence']['outcome']: f['status'] for f in fs},
                         {'succeed': 'known-debt', 'fail': 'new'})

    def test_resolved_cast_specializations(self):
        src = """module m;
          class dest; endclass
          class first; endclass
          class second; endclass
          class helper #(type T = dest);
            function void check(T src);
              dest d;
              if ($cast(d, src)) $display("ok");
            endfunction
          endclass
          helper#(dest) ok;
          helper#(first) a;
          helper#(second) b;
        endmodule"""
        entries = self.baseline(src)
        self.assertEqual(len(entries), 2)
        args = (*OPTIONS, '--baseline', 'known.json')
        for lang in ('ja', 'en'):
            fail, success = self.check(0, *args, '--lang', lang)['findings']
            self.assertEqual(fail['evidence']['outcome'], 'fail')
            pairs = fail['evidence']['classPairs']
            self.assertEqual(len(pairs), 2)
            self.assertIn('first', pairs[0]['source'])
            self.assertIn('second', pairs[1]['source'])
            self.assertEqual(len(success['evidence']['classPairs']), 1)
            self.assertEqual(success['evidence']['outcome'], 'succeed')
        self.write(src.replace('helper#(second) b;', 'helper#(first) b;'))
        fail, success = self.check(1, *args)['findings']
        self.assertEqual(fail['status'], 'new')
        self.assertEqual(success['status'], 'known-debt')

    def test_failed_analysis(self):
        entry, = self.baseline()
        self.waiver(entry)
        r = self.check(3, *OPTIONS, '--tidy', 'MissingCheck', '--waivers', 'waivers.json')
        self.assertEqual(r['policyNotes'], [])
        self.assertTrue(all(f['status'] == 'new' for f in r['findings']))
        self.write('module invalid(')
        self.check(2, *OPTIONS, '--waivers', 'waivers.json')
        r = self.invoke(*OPTIONS, '--format', 'baseline')
        self.assertEqual(r.returncode, 2)
        self.assertEqual(json.loads(r.stdout)['schema'], 'kirima-lint.report/1')
        self.assertFalse(json.loads(r.stdout)['complete'])


if __name__ == '__main__':
    unittest.main()
