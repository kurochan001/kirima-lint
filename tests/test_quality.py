# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Read-only, opt-in checks for clock paths, reset polarity and IP connections."""
import json
import unittest

from harness import ROOT, CliTestCase, ids
from test_editor import span
from test_saved import selection, verify


EXAMPLE = (ROOT / 'examples/rtl-quality.sv').read_text()
CONFIG = (ROOT / 'examples/rtl-quality.toml').read_text()
CLOCK, RESET, BUS, SWAP = RULES = [f'KL-RTL-{n:03}' for n in range(15, 19)]
OPTIONS = [arg for rule in RULES for arg in ('--check', rule)]


class QualityTest(CliTestCase):
    def test_example_and_options(self):
        path = self.write(EXAMPLE)
        config = self.write(CONFIG, 'checks.toml')
        self.assertTrue(self.check(0, path)['clean'])
        en = self.check(0, '--config', config, path)
        ja = self.check(0, '--lang', 'ja', *OPTIONS, path)
        self.assertEqual(en['configSha256'], ja['configSha256'])
        self.assertEqual(ids(en), RULES)
        self.assertEqual(ids(ja), RULES)
        self.assertFalse(en['clean'])
        self.assertIn('KL-RTL-018', self.invoke('--help').stdout)
        verify(en, dict(selection(en), setupFiles=en['setupFiles']), self.work)
        for a, b, token, link in zip(en['findings'], ja['findings'],
                                     ('gated', 'rst_n', 'stage', 'stop'),
                                     ('&', 'rst_n', 'stage', 'start')):
            self.assertEqual(a['severity'], 'advice')
            self.assertEqual(a['confidence'], 'medium')
            self.assertNotEqual(a['message'], b['message'])
            for key in ('ruleId', 'location', 'evidence', 'fingerprint'):
                self.assertEqual(a[key], b[key])
            self.assertEqual(span(EXAMPLE.encode(), a['location']), token)
            self.assertEqual(span(EXAMPLE.encode(), a['relatedLocations'][0]), link)
            self.assertEqual(ids(self.check(0, '--check', a['ruleId'], path)), [a['ruleId']])
            self.check(2, '--profile', 'tb', '--check', a['ruleId'], path)
        p = self.invoke(*OPTIONS, '--format', 'sarif', path)
        self.assertEqual(p.returncode, 0)
        results = json.loads(p.stdout)['runs'][0]['results']
        self.assertEqual([(r['ruleId'], r['level']) for r in results],
                         [(rule, 'note') for rule in RULES])

    def test_mixed_roles(self):
        rtl = self.write(EXAMPLE, 'rtl/example.sv')
        tb = self.write('module bench; endmodule\n', 'tb/bench.sv')
        args = ('--profile', 'mixed', *OPTIONS, rtl, tb)
        report = self.check(0, '--rtl-dir', 'rtl', '--tb-dir', 'tb', *args)
        self.assertEqual(ids(report), RULES)
        self.assertTrue(all(f['role'] == 'rtl' for f in report['findings']))
        verify(report, selection(report), self.work)
        for other in ('--tb-dir', '--shared-dir', '--external-dir'):
            self.assertTrue(self.check(0, '--rtl-dir', 'tb', other, 'rtl', *args)['clean'])

    def test_named_bus_reset(self):
        src = """module m(input logic a, b, rst_n, input logic [3:0] d, output logic [3:0] q);
  localparam logic [3:0] INIT = 4'd5;
  logic [3:0] data;
  always_ff @(posedge a or negedge rst_n)
    if (!rst_n) data <= RESET;
    else data <= d;
  always_ff @(posedge b) q <= data;
endmodule
"""
        for value, found in [("4'd5", [BUS]), ('INIT', [BUS]), ('d', [])]:
            with self.subTest(value=value):
                path = self.write(src.replace('RESET', value))
                self.assertEqual(ids(self.check(0, '--check', BUS, path)), found)

    def test_gated_clock(self):
        template = '''module m(input logic clk, alt, en, rst, d, output logic q);
  wire g;
  assign g = clk & en;
  always_ff @(posedge g) q <= d;
endmodule
'''
        for op in ('&', '|', '^', '&&', '||'):
            with self.subTest(op=op):
                src = template.replace('&', op)
                f, = self.check(0, '--check', CLOCK, self.write(src))['findings']
                self.assertEqual(f['evidence'], dict(inputs=['clk', 'en'], clock='g',
                                                     edge='posedge', operator=op))
        mux = template.replace('clk & en', 'en ? clk : alt').replace(
            'posedge g) q', 'negedge g or posedge rst) if (rst) q <= 0; else q')
        f, = self.check(0, '--check', CLOCK, self.write(mux))['findings']
        self.assertEqual(f['evidence']['inputs'], ['en', 'clk', 'alt'])
        self.assertEqual(f['evidence']['operator'], '?:')
        self.assertEqual(f['evidence']['edge'], 'negedge')
        inline = template.replace('posedge g', 'posedge (clk & en)').replace('always_ff', 'always')
        f, = self.check(0, '--check', CLOCK, self.write(inline))['findings']
        self.assertIn('clk & en', span(inline.encode(), f['location']))
        self.assertNotIn('clock', f['evidence'])
        for rhs in ('clk', '~clk', 'clk & clk', "clk & 1'b1", 'en ? clk : clk'):
            with self.subTest(rhs=rhs):
                self.assertTrue(self.check(0, '--check', CLOCK,
                                          self.write(template.replace('clk & en', rhs)))['clean'])
        for change in ('posedge clk', 'posedge g iff en'):
            self.assertTrue(self.check(0, '--check', CLOCK,
                                      self.write(template.replace('posedge g', change)))['clean'])

    def test_reset_polarity(self):
        src = '''module m(input logic clk, reset, d, output logic q);
  PROC @(EDGE reset, posedge clk)
    if (GUARD) q <= 1'b0; else q <= d;
endmodule
'''
        for guard, low in [('reset', False), ('!reset', True), ('~reset', True),
                           ("reset == 1'b0", True), ("1'b1 != reset", True),
                           ("reset != 1'b0", False), ("reset == '0", True),
                           ("'1 == reset", False)]:
            for proc in ('always', 'always_ff'):
                for edge in ('negedge', 'posedge'):
                    with self.subTest(guard=guard, edge=edge, proc=proc):
                        case = src.replace('GUARD', guard).replace('EDGE', edge).replace('PROC', proc)
                        r = self.check(0, '--check', RESET, self.write(case))
                        if low == (edge == 'negedge'):
                            self.assertTrue(r['clean'])
                        else:
                            f, = r['findings']
                            self.assertEqual(f['ruleId'], RESET)
                            self.assertEqual(f['evidence'], dict(clock='clk', reset='reset',
                                             activeLow=low, resetEdge=edge, assignedInReset=['q']))
        case = src.replace('GUARD', 'reset').replace('EDGE', 'negedge').replace('PROC', 'always_ff')
        for before, after in [('negedge reset, ', ''), ('(reset)', '(reset && d)'),
                              ('(reset)', '(d)'), ('q <= d', "q <= 1'b1"),
                              ("1'b0", "1'bx"), ('q <= d', 'q <= q'),
                              ('(reset)', "(reset == 'z)")]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, '--check', RESET,
                                          self.write(case.replace(before, after)))['clean'])

    def test_partial_reset_and_polarity_are_distinct(self):
        src = '''module m(input logic clk, rst_n, input logic [7:0] d,
         output logic [7:0] q, delay_q);
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) q <= '0;
    else begin
      q <= d;
      delay_q <= q;
    end
endmodule
'''
        args = ('--check', 'KL-RTL-013', '--check', RESET)
        for fill in ("'0", "'1", "'x", "'z"):
            with self.subTest(fill=fill):
                case = src.replace("'0", fill)
                known = fill in ("'0", "'1")
                r = self.check(0, *args, self.write(case))
                self.assertEqual(ids(r), ['KL-RTL-013'] if known else [])
                if known:
                    self.assertEqual(r['findings'][0]['evidence']['variable'], 'delay_q')
                mismatch = case.replace('negedge rst_n', 'posedge rst_n')
                r = self.check(0, *args, self.write(mismatch))
                self.assertEqual(ids(r), [RESET] if known else [])

    def test_cross_clock_bus(self):
        src = '''module m(input logic a,b, input logic [3:0] d, output logic [3:0] q);
  logic [3:0] stage;
  always_ff @(posedge a) stage <= d;
  always_ff @(negedge b) q <= stage;
endmodule
'''
        f, = self.check(0, '--check', BUS, self.write(src))['findings']
        self.assertEqual(f['evidence'], dict(signal='stage', width=4, writerClock='a',
                                         writerEdge='posedge', readerClock='b',
                                         readerEdge='negedge', readerTarget='q'))
        self.assertEqual([span(src.encode(), r) for r in f['relatedLocations']], ['stage', 'a', 'b'])
        for before, after in [('[3:0]', ''), ('negedge b', 'posedge a'),
                              ('negedge b', 'negedge a'), ('stage <= d', 'stage = d'),
                              ('q <= stage', 'if (a) q <= stage'), ('q <= stage', 'q <= ~stage')]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, '--check', BUS,
                                          self.write(src.replace(before, after)))['clean'])

    def test_bus_in_shared_block(self):
        src = '''module m(input logic a, b, rst_n, en, input logic [7:0] d, output logic [7:0] q,
         output logic seen);
  logic [7:0] stage, next;
  always_ff @(posedge a) stage <= d;
  always_ff @(posedge b) begin BODY end
endmodule
'''
        for body in ['q <= stage; seen <= en;', 'if (en) seen <= 1; else seen <= 0; q <= stage;',
                     'begin : word q <= stage; end seen <= ^d;', 'next <= stage; q <= next; seen <= en;']:
            with self.subTest(body=body):
                case = src.replace('BODY', body)
                f, = self.check(0, '--check', BUS, self.write(case))['findings']
                self.assertEqual(f['ruleId'], BUS)
                self.assertEqual(span(case.encode(), f['location']), 'stage')
                self.assertEqual(f['evidence'], dict(
                    signal='stage', width=8, writerClock='a', writerEdge='posedge', readerClock='b',
                    readerEdge='posedge', readerTarget='next' if 'next' in body else 'q'))
                self.assertEqual([span(case.encode(), r) for r in f['relatedLocations']],
                                 ['stage', 'a', 'b'])
                self.assertTrue(self.check(0, '--check', BUS, self.write(
                    case.replace('posedge b', 'posedge a')))['clean'])
        # Two buses in one block are separate transfers.
        r = self.check(0, '--check', BUS, self.write(
            src.replace('BODY', 'q <= stage; next <= stage; seen <= en;')))
        self.assertEqual([f['evidence']['readerTarget'] for f in r['findings']], ['q', 'next'])
        for body in ['q <= stage; q <= d; seen <= en;', 'q <= stage; if (en) q <= 0; seen <= en;',
                     'q <= stage; q[0] <= en; seen <= en;', 'q <= stage; {seen, q} <= 0;',
                     'if (en) q <= stage; seen <= en;', 'q = stage; seen = en;',
                     'q[3:0] <= stage[3:0]; q[7:4] <= d[7:4]; seen <= en;',
                     'q <= stage ^ d; seen <= en;', 'seen <= en; if (en) disable check; q <= stage;']:
            with self.subTest(body=body):
                case = src.replace('begin BODY', 'begin : check BODY').replace('BODY', body)
                self.assertTrue(self.check(0, '--check', BUS, self.write(case))['clean'])

    def test_shared_block_with_reset_and_writer(self):
        src = '''module m(input logic a, b, rst_n, en, input logic [7:0] d, output logic [7:0] q,
         output logic sent, seen);
  logic [7:0] stage;
  always_ff @(posedge a) begin stage <= d; sent <= en; end
  always_ff @(posedge b or negedge rst_n)
    if (!rst_n) begin q <= '0; seen <= 0; end
    else begin q <= stage; seen <= en; end
endmodule
'''
        self.assertEqual(ids(self.check(0, '--check', BUS, self.write(src))), [BUS])
        for before, after in [("q <= '0;", ''), ("q <= '0;", 'q <= d;'), ("q <= '0;", "q <= 'x;"),
                              ("q <= '0;", "q <= '0; q <= 1;"),
                              ('sent <= en;', 'sent <= en; if (en) stage <= 0;')]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, '--check', BUS,
                                          self.write(src.replace(before, after)))['clean'])

    def test_async_transfer_and_reset_boundaries(self):
        src = '''module m(input logic a, b, rst_n, input logic [7:0] d, output logic [7:0] q);
  logic [7:0] stage;
  always_ff @(negedge rst_n or posedge a)
    if (!rst_n) stage <= '0; else stage <= d;
  always_ff @(posedge b or negedge rst_n)
    if (!rst_n) q <= '0; else q <= stage;
endmodule
'''
        f, = self.check(0, *OPTIONS, self.write(src))['findings']
        self.assertEqual(f['ruleId'], BUS)
        self.assertEqual((f['evidence']['writerClock'], f['evidence']['readerClock']), ('a', 'b'))
        for before, after in [('posedge b', 'posedge a'), ('!rst_n', 'rst_n'),
                              ("stage <= '0", 'stage <= d'), ("q <= '0", "q <= 'x"),
                              ("q <= '0", "q <= 'z"),
                              ('!rst_n', '!rst_n && a')]:
            with self.subTest(change=after):
                self.assertTrue(self.check(0, '--check', BUS,
                                          self.write(src.replace(before, after)))['clean'])

    def test_shared_instances_and_controls(self):
        src = EXAMPLE + '''
module top(input logic clk, other_clk, enable, rst_n, start, stop, input logic [7:0] data,
           output logic f1, v1, a1, f2, v2, a2, output logic [7:0] x1, x2);
  rtl_quality a(clk, other_clk, enable, rst_n, start, stop, data, f1, v1, a1, x1);
  rtl_quality b(clk, other_clk, enable, rst_n, start, stop, data, f2, v2, a2, x2);
endmodule
'''
        r = self.check(0, *OPTIONS, self.write(src))
        self.assertEqual(ids(r), RULES)
        for f in r['findings']:
            suffix = '.u_rx' if f['ruleId'] == SWAP else ''
            self.assertEqual(set(f['instances']), {'top.a' + suffix, 'top.b' + suffix})
        control = (src.replace('posedge gated) flag', 'posedge clk) if (enable) flag')
                   .replace('posedge rst_n', 'negedge rst_n')
                   .replace('posedge other_clk', 'posedge clk')
                   .replace('u_rx(stop, start, accept)', 'u_rx(start, stop, accept)'))
        self.assertTrue(self.check(0, *OPTIONS, self.write(control))['clean'])

    def test_input_swaps(self):
        src = '''module cell_pair(input logic a, c, b, output logic y);
  assign y = a && c && !b;
endmodule
module m(input logic a, b, c, output logic y);
  cell_pair u(b, c, a, y);
endmodule
'''
        f, = self.check(0, '--check', SWAP, self.write(src))['findings']
        self.assertEqual(f['evidence'], dict(firstPort='a', firstSignal='b',
                                         secondPort='b', secondSignal='a', width=1))
        self.assertEqual(f['instances'], ['m.u'])
        self.assertEqual([span(src.encode(), r) for r in f['relatedLocations']], ['a', 'a', 'b'])
        for mapping in ('a, c, b, y', 'b, a, c, y', 'b, c, ~a, y',
                        '.a(b), .b(a), .c(c), .y(y)', '.*'):
            with self.subTest(mapping=mapping):
                self.assertTrue(self.check(0, '--check', SWAP,
                                          self.write(src.replace('b, c, a, y', mapping)))['clean'])


if __name__ == '__main__':
    unittest.main()
