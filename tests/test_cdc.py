# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Independent CDC structural checks, diagnostic navigation and text diagrams."""
import json
import unittest

from harness import ROOT, CliTestCase, ids
from test_editor import span
from test_saved import selection, verify


EXAMPLE = (ROOT / 'examples/cdc.sv').read_text()
CONFIG = (ROOT / 'examples/cdc.toml').read_text()
BUS, SINGLE, MULTI = CHECKS = ['KL-RTL-017', 'KL-RTL-019', 'KL-RTL-020']
JOINS = ('--check', SINGLE, '--check', MULTI)
ALL = ('--check', BUS, *JOINS)
PAIR = '''module m(input logic clk_a, clk_b, clk_c, d, e, rst_n, output logic y);
  logic p, q, x1, x2, z1, z2;
  always_ff @(posedge clk_a) p <= d;
  always_ff @(posedge clk_a) q <= e;
  always_ff @(posedge clk_b) x1 <= p;
  always_ff @(posedge clk_b) x2 <= x1;
  always_ff @(posedge clk_b) z1 <= q;
  always_ff @(posedge clk_b) z2 <= z1;
  assign y = x2 & z2;
endmodule
'''


class CdcTest(CliTestCase):
    def test_config_and_locations(self):
        name = self.write(EXAMPLE)
        self.assertTrue(self.check(0, name)['clean'])
        config = self.write(CONFIG, 'cdc.toml')
        en = self.check(0, '--config', config, name)
        ja = self.check(0, '--lang', 'ja', *ALL, name)
        self.assertEqual(ids(en), CHECKS)
        self.assertEqual(ids(ja), CHECKS)
        self.assertEqual(en['configSha256'], ja['configSha256'])
        verify(en, dict(selection(en), setupFiles=en['setupFiles']), self.work)
        for a, b, token in zip(en['findings'], ja['findings'], ('word_in', '^', '&&')):
            rule = a['ruleId']
            self.assertEqual(ids(self.check(0, '--check', rule, name)), [rule])
            self.check(2, '--profile', 'tb', '--check', rule, name)
            self.assertEqual(a['severity'], 'advice')
            self.assertEqual(a['confidence'], 'medium')
            self.assertIn('CDC', a['message'])
            self.assertIn('CDC', b['message'])
            self.assertNotEqual(a['message'], b['message'])
            self.assertNotIn('[FF ', a['message'])
            self.assertEqual(span(EXAMPLE.encode(), a['location']), token)
            for key in ('fingerprint', 'evidence', 'location'):
                self.assertEqual(a[key], b[key])
        _, single, multi = en['findings']
        for f, signals in [(single, ['req', 'a1', 'a2', 'b1', 'b2']),
                           (multi, ['req', 'a1', 'a2', 'ok', 'c1', 'c2'])]:
            self.assertEqual([span(EXAMPLE.encode(), r) for r in f['relatedLocations']], signals)
            e = f['evidence']
            self.assertEqual((e['sourceClock'], e['destinationClock']), ('src_clk', 'dst_clk'))
            self.assertEqual(e['left'], dict(source='req', firstStage='a1', stages=2, output='a2'))
            self.assertEqual(e['right']['source'], 'req' if f is single else 'ok')
        run, = json.loads(self.invoke(*ALL, '--format', 'sarif', name).stdout)['runs']
        for r, f in zip(run['results'], en['findings']):
            self.assertEqual(r['level'], 'note')
            self.assertEqual(r['properties']['evidence'], f['evidence'])
            self.assertNotIn('[FF ', r['message']['text'])

    def test_operators_and_stages(self):
        for expr in ('x2 && z2', 'x2 | !z2', '~x2 ^ z2', 'x2 == z2', 'x2 != z2'):
            with self.subTest(expr=expr):
                path = self.write(PAIR.replace('x2 & z2', expr))
                self.assertEqual(ids(self.check(0, *ALL, path)), [MULTI])
        src = PAIR.replace('logic p,', 'logic x3, p,').replace(
            'assign y = x2 & z2;', '''always_ff @(posedge clk_b) x3 <= x2;
  always_comb y = !x3 || z2;''')
        path = self.write(src.replace('posedge', 'negedge'))
        f, = self.check(0, *ALL, path)['findings']
        self.assertEqual(f['evidence']['left']['stages'], 3)
        self.assertEqual(f['evidence']['right']['stages'], 2)
        self.assertEqual(f['evidence']['destinationEdge'], 'negedge')
        text = self.invoke(*JOINS, path).stdout
        self.assertIn('negedge clk_b', text)
        self.assertIn('[FF x1] -> [+1 FF] -> [FF x3] -> [!]', text)
        self.assertIn('+-> [||]', text)

    def test_text_diagrams(self):
        name = self.write(EXAMPLE)
        for lang in ('ja', 'en'):
            text = self.invoke(*ALL, '--lang', lang, name).stdout
            self.assertIn('[FF word_in] -- 8 bit --> [FF word_out]', text)
            self.assertEqual(text.count('posedge src_clk'), 3)
            self.assertEqual(text.count('posedge dst_clk'), 3)
            self.assertEqual(text.count('[FF req]'), 2)
            self.assertIn('[FF ok]', text)
            self.assertIn('+-> [^]', text)
            self.assertIn('+-> [&&]', text)
            self.assertIn('[FF b1] -> [FF b2]', text)
        for source in ('p', 'q'):
            src = PAIR.replace('z1 <= q', 'z1 <= ' + source).replace(
                'clk_a', 'system_high_frequency_clock').replace('x1', 'req_capture_stage')
            text = self.invoke(*JOINS, self.write(src)).stdout
            top, center, bottom = [line for line in text.splitlines() if line.startswith('    ')][1:]
            self.assertEqual(top.rindex('+'), center.rindex('+'))
            self.assertEqual(bottom.rindex('+'), center.rindex('+'))
            if source == 'p':
                self.assertEqual(top.index('+'), center.index('|'))
                self.assertEqual(bottom.index('+'), center.index('|'))
            else:
                self.assertNotIn('|', center)

    def test_bits_of_source_register(self):
        src = PAIR.replace('logic p, q,', 'logic [1:0] bus; logic').replace(
            'p <= d;', 'bus <= {d, e};').replace('  always_ff @(posedge clk_a) q <= e;', '')
        for index, expected in [(0, SINGLE), (1, MULTI)]:
            case = src.replace('x1 <= p;', 'x1 <= bus[0];').replace(
                'z1 <= q;', f'z1 <= bus[{index}];')
            path = self.write(case)
            f, = self.check(0, *ALL, path)['findings']
            self.assertEqual(f['ruleId'], expected)
            self.assertEqual(f['evidence']['left']['bit'], 0)
            self.assertEqual(f['evidence']['right']['bit'], index)
            self.assertIn(f'[FF bus[{index}]]', self.invoke(*ALL, path).stdout)
            dynamic = case.replace('bus[0];', 'bus[d];')
            self.assertTrue(self.check(0, *ALL, self.write(dynamic))['clean'])

    def test_masked_join(self):
        def source(join, extra=''):
            return PAIR.replace('assign y = x2 & z2;', extra + f'assign y = {join};')
        for join, token, side in [
                ('(e & x2) && z2', '&&', 'left'), ('x2 | (z2 || e)', '|', 'right'),
                ('e & x2 & z2', '&', 'left'), ('(~e & !x2) ^ z2', '^', 'left')]:
            with self.subTest(join=join):
                src = source(join)
                path = self.write(src)
                f, = self.check(0, *ALL, path)['findings']
                self.assertEqual(f['ruleId'], MULTI)
                self.assertEqual(span(src.encode(), f['location']), token)
                data = f['evidence']
                self.assertEqual((data['sourceClock'], data['destinationClock']), ('clk_a', 'clk_b'))
                self.assertEqual((data['left']['source'], data['left']['output']), ('p', 'x2'))
                self.assertEqual((data['right']['source'], data['right']['output']), ('q', 'z2'))
                mask = data[side]['mask']
                self.assertEqual(mask['signal'], 'e')
                self.assertEqual(mask.get('inversion'), '~' if '~e' in join else None)
                self.assertNotIn('mask', data['right' if side == 'left' else 'left'])
                spans = [span(src.encode(), r) for r in f['relatedLocations']]
                self.assertEqual(spans, ['p', 'x1', 'x2', 'q', 'z1', 'z2', mask['operator']])
        self.assertIn('[FF x1] -> [FF x2] -> [!] -> [& ~e] -', self.invoke(*ALL, path).stdout)
        # The inner or the first direct join is enough. Do not report it twice.
        for join in ('e && (x2 && z2)', 'x2 && z2 && e'):
            self.assertEqual(ids(self.check(0, *ALL, self.write(source(join)))), [MULTI])
        for join, extra in [
                ('(e & x2) | (~e & z2)', ''),  # a multiplexer selects one input
                ('(e & x2) && (e & z2)', ''), ('e ? x2 : z2', ''),
                ('(e & x2) && e', ''), ('(e & x2) && x2', ''),  # one synchronized signal
                ('(e ^ x2) && z2', ''), ('((e & d) & x2) && z2', ''), ('!(e & x2) && z2', ''),
                ('(x1 & x2) && z2', ''), ('(e & x1) && z2', ''), ("(1'b1 & x2) && z2", ''),
                ('(ON & x2) && z2', "localparam logic ON = 1'b1; ")]:
            with self.subTest(join=join):
                self.assertTrue(self.check(0, *ALL, self.write(source(join, extra)))['clean'])
        masked = source('(e & x2) && z2')
        for before, after in [('posedge clk_b', 'posedge clk_a'), ('posedge clk_a) q', 'posedge clk_c) q'),
                              ('z1 <= q', 'z1 <= p')]:  # the same source remains out of range
            with self.subTest(change=after):
                self.assertTrue(self.check(0, *ALL, self.write(masked.replace(before, after)))['clean'])

    def test_resets_and_joins(self):
        src = '''module m(input logic a,b,d,rst_n, output logic y);
  logic s, x1, x2, z1, z2;
  always @(posedge a) s <= d;
  always @(negedge rst_n or posedge b) begin
    if (!rst_n) begin x1 <= '0; x2 <= '0; z1 <= '0; z2 <= '0; end
    else begin x1 <= s; z1 <= s; x2 <= x1; z2 <= z1; end
  end
  assign y = x2 ^ z2;
endmodule
'''
        for join in ['wire w = x2 ^ z2; assign y = w;', 'always_comb y = x2 ^ z2;',
                     'always_ff @(posedge b) y <= x2 ^ z2;',
                     'always_comb if (x2 ^ z2) y = d; else y = 0;']:
            with self.subTest(join=join):
                case = src.replace('assign y = x2 ^ z2;', join)
                self.assertEqual(ids(self.check(0, *ALL, self.write(case))), [SINGLE])
        for before, after in [('!rst_n', 'rst_n'), ("x1 <= '0", 'x1 <= d'),
                              ('x1 <= s;', 'x1 <= s; x1 <= d;'), ("'0", "'x")]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, *ALL, self.write(src.replace(before, after)))['clean'])

    def test_constant_source(self):
        fanout = 'KL-RTL-021'
        src = """module m(input logic a, b, d, output logic y, z);
  localparam logic TIE = 1'b0;
  typedef enum logic {OFF, ON} state_t;
  logic s, first;
  always_ff @(posedge a) s <= d;
  always_ff @(posedge b) first <= s;
  always_ff @(posedge b) y <= first;
  always_ff @(posedge b) z <= first;
endmodule
"""
        self.assertEqual(ids(self.check(0, '--check', fanout, self.write(src))), [fanout])
        for value in ("1'b0", "'0", 'TIE', '!TIE', 'ON'):
            with self.subTest(value=value):
                path = self.write(src.replace('s <= d', f's <= {value}'))
                self.assertTrue(self.check(0, '--check', fanout, path)['clean'])

    def test_exclusions(self):
        for before, after in [
                ('posedge clk_b', 'posedge clk_a'),  # no change of clock
                ('posedge clk_a) q', 'posedge clk_c) q'),  # unrelated sources
                ('posedge clk_a) q', 'negedge clk_a) q'),
                ('posedge clk_b) z', 'posedge clk_c) z'),  # different receivers
                ('posedge clk_b) z', 'negedge clk_b) z'),
                ('posedge clk_b) z2', 'negedge clk_b) z2'),
                ('x2 & z2', 'x2 & x2'), ('x2 & z2', 'x1 & z2'),  # no second chain
                ('z2 <= z1', 'z2 <= x1'),  # same first stage
                ('x1 <= p', 'x1 <= d'),  # unknown launch clock
                ('q <= e', "q <= 1'b0"), ('x1 <= p', 'x1 <= ~p'),
                ('x2 <= x1', 'x2 <= x1 && d'), ('x2 <= x1', 'x2 = x1'),
                ('z1 <= q', 'if (e) z1 <= q'), ('z1 <= q', 'z1 <= z2'),
                ('x2 & z2', 'x2'),
                ('assign y = x2 & z2;', 'always_comb begin y = e; assert(x2 & z2); end')]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, *ALL, self.write(PAIR.replace(before, after)))['clean'])

    def test_scopes_and_instances(self):
        src = PAIR + '''module top(input logic a,b,c,d,e,r, output logic out1,out2);
  m u1(a,b,c,d,e,r,out1);
  m u2(a,b,c,d,e,r,out2);
endmodule
'''
        rtl = self.write(src, 'rtl/design.sv')
        tb = self.write('module tb; endmodule', 'tb/bench.sv')
        args = ('--profile', 'mixed', *JOINS, rtl, tb)
        report = self.check(0, '--rtl-dir', 'rtl', '--tb-dir', 'tb', *args)
        f, = report['findings']
        self.assertEqual(f['ruleId'], MULTI)
        self.assertEqual(f['role'], 'rtl')
        self.assertCountEqual(f['instances'], ['top.u1', 'top.u2'])
        for opt in ('--tb-dir', '--shared-dir', '--external-dir'):
            self.assertTrue(self.check(0, '--rtl-dir', 'tb', opt, 'rtl', *args)['clean'])


if __name__ == '__main__':
    unittest.main()
