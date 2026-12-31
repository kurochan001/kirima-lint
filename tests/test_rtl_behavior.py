# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Opt-in CDC stage, register update, sensitivity and expression checks."""
import json
import unittest

from harness import ROOT, CliTestCase, ids
from test_editor import span
from test_saved import selection, verify


def example(name):
    return tuple((ROOT / f'examples/{name}.{ext}').read_text() for ext in ('sv', 'toml'))


STAGES, STAGE_CONFIG = example('cdc-stages')
BEHAVIOR, BEHAVIOR_CONFIG = example('rtl-behavior')
RULES = [f'KL-RTL-{n:03}' for n in range(21, 31)]
FANOUT, BETWEEN, EDGE, BEFORE, OVERWRITE, LOAD, SENSITIVE, INVERT, UNKNOWN, INDEX = RULES


def options(checks):
    return [v for rule in checks for v in ('--check', rule)]


class BehaviorTest(CliTestCase):
    def test_reports(self):
        for src, cfg, rules, tokens, code in [
                (STAGES, STAGE_CONFIG, RULES[:4], ['shared_ff', '&', 'half_cycle', '&&'], 0),
                (BEHAVIOR, BEHAVIOR_CONFIG, RULES[4:], ['q', 'seed', 'e', '~', '==', 'index'], 1)]:
            path = self.write(src)
            config = self.write(cfg, 'checks.toml')
            default = self.check(code, path)
            self.assertEqual(ids(default), ['slang/int-bool-conv'] if code else [])
            en = self.check(code, '--config', config, path)
            verify(en, dict(selection(en), setupFiles=en['setupFiles']), self.work)
            ja = self.check(code, '--lang', 'ja', *options(rules), path)
            self.assertEqual(ids(en), rules)
            self.assertEqual(ids(ja), rules)
            self.assertEqual(en['configSha256'], ja['configSha256'])
            sarif = self.invoke('--format', 'sarif', *options(rules), path)
            self.assertEqual(sarif.returncode, code)
            results = json.loads(sarif.stdout)['runs'][0]['results']
            self.assertEqual([r['ruleId'] for r in results], rules)
            for f, g, token, sr in zip(en['findings'], ja['findings'], tokens, results):
                rule = f['ruleId']
                with self.subTest(rule=rule):
                    self.assertEqual(f['severity'], 'warning' if rule == INVERT else 'advice')
                    self.assertEqual(sr['level'], 'warning' if rule == INVERT else 'note')
                    self.assertNotEqual(f['message'], g['message'])
                    self.assertTrue(f['relatedLocations'])
                    for key in ('location', 'fingerprint', 'evidence'):
                        self.assertEqual(f[key], g[key])
                    self.assertEqual(span(src.encode(), f['location']), token)
                    single = self.check(code, '--check', rule, path)
                    self.assertEqual([i for i in ids(single) if i in RULES], [rule])
                    self.check(2, '--profile', 'tb', '--check', rule, path)
                    if rule == INVERT:
                        original, = f['originalDiagnostics']
                        self.assertEqual(original['id'], 'int-bool-conv')
                        self.assertEqual(original['message'], default['findings'][0]['message'])

    def test_stage_diagrams(self):
        path = self.write(STAGES)
        args = options(RULES[:4])
        for lang in ('en', 'ja'):
            text = self.invoke('--lang', lang, *args, path).stdout
            self.assertEqual(text.count('posedge src_clk -> posedge dst_clk'), 4)
            self.assertIn('[FF shared_ff] --+-> [FF copy_a]', text)
            self.assertIn('+-> [FF copy_b]', text)
            self.assertIn('[FF raw] -> [raw & en] -> [FF filtered]', text)
            self.assertIn('posedge dst_clk -> negedge dst_clk', text)
            self.assertIn('([FF req] && [FF ok]) -> [FF first] -> [FF combined]', text)
        first, between, edge, before = self.check(0, *args, path)['findings']
        self.assertEqual(first['evidence']['outputs'], ['copy_a', 'copy_b'])
        self.assertEqual(between['evidence']['inputs'], ['raw', 'en'])
        self.assertEqual(edge['evidence']['outputEdge'], 'negedge')
        self.assertEqual(before['evidence']['inputs'], ['req', 'ok'])

    def test_stage_controls(self):
        for rule, target, change in [
                (FANOUT, 'copy_b <= shared_ff;', 'copy_b <= copy_a;'),
                (FANOUT, 'shared_ff <= req;', 'shared_ff <= d;'),
                (BETWEEN, 'raw & en', 'raw'), (BETWEEN, 'raw & en', "raw & 1'b1"),
                (BETWEEN, 'raw <= req;', 'raw <= d;'),
                (EDGE, 'negedge dst_clk', 'posedge dst_clk'),
                (EDGE, 'negedge dst_clk', 'negedge src_clk'),
                (BEFORE, 'req && ok', 'req && en'), (BEFORE, 'req && ok', 'req && req'),
                (BEFORE, 'combined <= first;', 'combined <= req;')]:
            with self.subTest(rule=rule, change=change):
                src = STAGES.replace(target, change)
                self.assertTrue(self.check(0, '--check', rule, self.write(src))['clean'])
        local = STAGES.replace('posedge src_clk', 'posedge dst_clk')
        self.assertTrue(self.check(0, *options(RULES[:4]), self.write(local))['clean'])
        for gate in ('!raw', '~raw', 'en | raw', 'raw ^ en', 'en && raw'):
            src = STAGES.replace('raw & en', 'gate_out').replace(
                '  // 022:', f'  wire gate_out = {gate};\n  // 022:')
            self.assertEqual(ids(self.check(0, '--check', BETWEEN, self.write(src))), [BETWEEN])
        inline = STAGES.replace('first <= both;', 'first <= req || ok;')
        self.assertEqual(ids(self.check(0, '--check', BEFORE, self.write(inline))), [BEFORE])

    def test_clocked_updates(self):
        template = '''module m(input logic c,d,e,rst_n,seed, output logic q,r);
  always_ff @(posedge c) begin q <= d; r <= q; q <= e; end
endmodule
'''
        f, = self.check(0, '--check', OVERWRITE, self.write(template))['findings']
        self.assertEqual(f['evidence'], dict(register='q', clock='c'))
        self.assertLess(f['location']['column'], f['relatedLocations'][0]['column'])
        for change in ('', 'if (d) q <= e;', 'q <= #1 e;'):
            src = template.replace('q <= e;', change)
            self.assertTrue(self.check(0, '--check', OVERWRITE, self.write(src))['clean'])
        reset = '''module m(input logic c,d,rst_n,seed, output logic q);
  always_ff @(negedge rst_n, posedge c) if (!rst_n) q <= seed; else q <= d;
endmodule
'''
        f, = self.check(0, '--check', LOAD, self.write(reset))['findings']
        self.assertEqual(f['evidence']['control'], 'rst_n')
        for before, after in [('<= seed', "<= '0"), ('<= seed', '<= rst_n'),
                              ('<= seed', '<= d'), ('<= seed', '<= q'),
                              ('negedge rst_n, ', ''), ('!rst_n', 'rst_n')]:
            self.assertTrue(self.check(0, '--check', LOAD,
                                       self.write(reset.replace(before, after)))['clean'])

    def test_sensitivity(self):
        template = '''module m(input logic a,b,c, output logic y);
  always @(a or b) y = a ? b : c;
endmodule
'''
        for body in ('y = a ? b : c;', 'if (a) y = b; else y = c;',
                     'y = a & (b ^ c) & c;'):
            src = template.replace('y = a ? b : c;', body)
            f, = self.check(0, '--check', SENSITIVE, self.write(src))['findings']
            self.assertEqual(f['evidence'], dict(missing='c', target='y'))
        single = template.replace('a or b', 'a')
        r = self.check(0, '--check', SENSITIVE, self.write(single))
        self.assertEqual([f['evidence']['missing'] for f in r['findings']], ['b', 'c'])
        for before, after in [('a or b', 'a,b,c'), ('a or b', 'posedge a'),
                              ('@(a or b)', '@*'), ('a ? b : c', 'c'),
                              ('a ? b : c', 'a ? y : c'), ('y =', 'y <='),
                              ('y = a ? b : c;', 'if (a) y = c;')]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, '--check', SENSITIVE,
                                           self.write(template.replace(before, after)))['clean'])

    def test_condition_controls(self):
        template = '''module m(input logic [3:0] a, input logic d, output logic y);
  always_comb if (GUARD) y = 1; else y = 0;
endmodule
'''
        for guard in ('~d', '!a', '~a == 0', "d === 1'bx", "1'bz !== d",
                      "d == 1'b0", '$isunknown(a)', 'd != d && d'):
            with self.subTest(guard=guard):
                path = self.write(template.replace('GUARD', guard))
                r = self.invoke(*options([INVERT, UNKNOWN]), '--format', 'json', path)
                self.assertIn(r.returncode, (0, 1))
                self.assertTrue(set(ids(json.loads(r.stdout))).isdisjoint([INVERT, UNKNOWN]))
        for guard in ("a != 4'b00z1", "4'hx == a", "d == 'x", "'z != d"):
            with self.subTest(guard=guard):
                f, = self.check(0, '--check', UNKNOWN,
                                self.write(template.replace('GUARD', guard)))['findings']
                self.assertEqual(f['ruleId'], UNKNOWN)
        for guard in ('~a', '(~a)'):
            with self.subTest(guard=guard):
                r = self.check(1, '--check', INVERT, self.write(template.replace('GUARD', guard)))
                self.assertEqual(ids(r), [INVERT])

    def test_index_bounds(self):
        template = '''module m(input logic [7:0] vec, input logic [1:0] i, output logic y);
  assign y = vec[i];
endmodule
'''
        f, = self.check(0, '--check', INDEX, self.write(template))['findings']
        self.assertEqual(f['evidence'], dict(vector='vec', index='i', width=8, indexWidth=2,
                                             maxIndex=3))
        for before, after in [('[1:0]', '[2:0]'), ('[7:0]', '[3:0]'), ('[7:0]', '[8:1]'),
                              ('[1:0]', 'signed [1:0]'), ('[i]', "[2'b01]"),
                              ('[i]', '[i+1]')]:
            with self.subTest(change=after):
                path = self.write(template.replace(before, after))
                self.assertTrue(self.check(0, '--check', INDEX, path)['clean'])

    def test_mixed_scope_and_reused_instances(self):
        top = '''
module top(input logic a,b,d,e,en,output logic [4:0] y,z);
  cdc_stages a0(a,b,d,e,en,y[0],y[1],y[2],y[3],y[4]);
  cdc_stages a1(a,b,d,e,en,z[0],z[1],z[2],z[3],z[4]);
endmodule
'''
        rtl = self.write(STAGES + top, 'rtl/stages.sv')
        extra = self.write(BEHAVIOR.replace('~flags', '!flags'), 'rtl/behavior.sv')
        tb = self.write('module tb; endmodule', 'tb/tb.sv')
        args = ('--profile', 'mixed', *options(RULES), rtl, extra, tb)
        r = self.check(0, '--rtl-dir', 'rtl', '--tb-dir', 'tb', *args)
        self.assertCountEqual(ids(r), [k for k in RULES if k != INVERT])
        for f in r['findings']:
            if f['ruleId'] in RULES[:4]:
                self.assertCountEqual(f['instances'], ['top.a0', 'top.a1'])
            self.assertEqual(f['role'], 'rtl')
        for opt in ('--tb-dir', '--shared-dir', '--external-dir'):
            self.assertTrue(self.check(0, '--rtl-dir', 'tb', opt, 'rtl', *args)['clean'])


if __name__ == '__main__':
    unittest.main()
