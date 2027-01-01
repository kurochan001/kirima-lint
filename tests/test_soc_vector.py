# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compatibility advice for the two interacting always_comb processes in M7a-4."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

CHECK = 'KL-RTL-056'
HEADER = """module demo(input logic delegate, trace_en,
            input logic [15:0] base, alt,
            output logic [15:0] vector, trace_addr);
  logic redirect;
"""
CONTROL = """  always_comb begin
    redirect = 1'b0;
    if (delegate) redirect = 1'b1;
    trace_addr = '0;
    if (trace_en) trace_addr = vector;
  end
"""
MUX = """  always_comb begin
    vector = base;
    if (redirect) vector = alt;
  end
"""
BRANCH = """  always_comb begin
    if (redirect) vector = alt;
    else vector = base;
  end
"""
DEMO = HEADER + CONTROL + MUX + 'endmodule\n'


class SocVectorTest(CliTestCase):
    def inspect(self, source, hit=False, *args):
        path = self.write(source)
        baseline = self.check(0, '--profile', 'rtl', '--check', 'KL-RTL-051', *args, path)
        self.assertEqual(ids(baseline), [])
        report = self.check(0, '--profile', 'rtl', '--check', CHECK, *args, path)
        self.assertEqual(ids(report), [CHECK] if hit else [])
        if hit:
            f, = report['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertIn('0.7.5', f['message'])
            self.assertEqual(f['evidence'],
                             dict(selector='redirect', selected='vector', consumer='trace_addr'))
            self.assertEqual(span(source.encode(), f['location']), 'vector')
            self.assertEqual(len(f['relatedLocations']), 3)
            return f

    def test_selector_block_observes_mux(self):
        finding = self.inspect(DEMO, True)
        self.assertEqual(finding['location']['line'], 13)
        self.assertEqual({item['line'] for item in finding['relatedLocations']}, {7, 9, 12})
        self.inspect(HEADER + MUX + CONTROL + 'endmodule\n', True)
        self.inspect(DEMO.replace("1'b0", '0').replace("1'b1", '1'), True)
        self.inspect(DEMO.replace('if (redirect) vector = alt;',
                                  'if (redirect) begin vector = alt; end'), True)

    def test_direct_observation(self):
        direct = DEMO.replace("trace_addr = '0;\n    if (trace_en) ", '')
        self.inspect(direct, True, '--lang', 'ja')
        self.inspect(direct.replace(MUX, BRANCH))

    def test_alternative_mux(self):
        code = DEMO.replace(MUX, '`ifdef VECTOR_MUX\n' + BRANCH + '`else\n' + MUX + '`endif\n')
        self.inspect(code, True)
        self.inspect(code, False, '-D', 'VECTOR_MUX')

    def test_missing_dependency(self):
        for before, after in [('trace_addr = vector', 'trace_addr = base'),
                              ('if (redirect)', 'if (delegate)'),
                              ('vector = alt', 'vector = base'),
                              ('redirect = 1\'b1', 'redirect = 1\'b0'),
                              ('vector = alt', 'vector = trace_addr'),
                              ('if (delegate)', 'if (1\'b1)'),
                              ('always_comb', 'always @*')]:
            with self.subTest(before=before, after=after):
                self.inspect(DEMO.replace(before, after))

    def test_separate_trace(self):
        separate = CONTROL.replace("    trace_addr = '0;", "  end\n  always_comb begin\n"
                                   "    trace_addr = '0;")
        self.inspect(DEMO.replace(CONTROL, separate))
        self.inspect(DEMO.replace(CONTROL, "  assign redirect = delegate;\n"
                                  "  assign trace_addr = trace_en ? vector : '0;\n"))


if __name__ == '__main__':
    unittest.main()
