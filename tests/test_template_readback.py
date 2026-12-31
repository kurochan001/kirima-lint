# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""High bits discarded on a read mux or on a connection of equal width."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

MASK, PAD = 'KL-RTL-048', 'KL-RTL-049'
OPTIONS = ('--profile', 'rtl', '--check', MASK, '--check', PAD)
MUX = """module m(input logic sa, sb, sc, input logic [7:0] a, b, c, output logic [7:0] data);
  always_comb begin
    data = '0;
    if (sa) data[7:0] = a;
    if (sb) data[7:0] = b & 8'h0f;
    if (sc) data[7:0] = c;
  end
endmodule
"""
PORT = """module sink(input logic [7:0] count);
endmodule
module m(input logic [7:0] cycles);
  sink u(.count({4'd0, cycles[3:0]}));
endmodule
"""


class TemplateReadbackTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(report), list(expected))
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_single_mask_on_register_inputs(self):
        for src in (MUX, MUX.replace('data[7:0]', 'data'),
                    MUX.replace("b & 8'h0f", "8'h0f & b")):
            with self.subTest(src=src):
                (site, evidence), = self.inspect(src, MASK)
                self.assertEqual(site, "8'h0f")
                self.assertEqual(evidence, dict(source='b', selector='sb', destination='data',
                                                width=8, keptWidth=4, unmaskedPeers=2))

    def test_other_masks(self):
        for value in ("8'hff", "8'h00", "8'h05", "8'hf0", "8'hxf", 'a'):
            with self.subTest(value=value):
                self.inspect(MUX.replace("8'h0f", value))

    def test_insufficient_or_different_peers(self):
        for src in (MUX.replace(" & 8'h0f", ''), MUX.replace("data = '0;", "data = '1;"),
                    MUX.replace('if (sc) data[7:0] = c;', ''),
                    MUX.replace('if (sc)', 'if (sa)'), MUX.replace(' = c;', ' = a;'),
                    MUX.replace(' = a;', " = a & 8'h0f;"),
                    MUX.replace('data[7:0] = a;', 'data[3:0] = a[3:0];')):
            with self.subTest(src=src):
                self.inspect(src)

    def test_input_truncated_and_padded(self):
        for src in (PORT, PORT.replace(".count({4'd0, cycles[3:0]})", "{4'd0, cycles[3:0]}")):
            with self.subTest(src=src):
                (site, evidence), = self.inspect(src, PAD)
                self.assertEqual(site, "{4'd0, cycles[3:0]}")
                self.assertEqual(evidence, dict(source='cycles', port='count',
                                                width=8, keptWidth=4))

    def test_other_connections(self):
        for src in (PORT.replace("{4'd0, cycles[3:0]}", 'cycles'),
                    PORT.replace("4'd0", "4'd1"), PORT.replace("4'd0", "4'hx"),
                    PORT.replace("4'd0", 'cycles[7:4]'),
                    PORT.replace('[3:0]', '[7:4]'), PORT.replace('[7:0] cycles', '[3:0] cycles'),
                    PORT.replace('[7:0] cycles', '[15:0] cycles'),
                    PORT.replace('[7:0] cycles', '[0:7] cycles').replace('[3:0]', '[4:7]')):
            with self.subTest(src=src):
                self.inspect(src)


if __name__ == '__main__':
    unittest.main()
