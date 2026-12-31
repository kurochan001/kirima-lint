# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Distinguish a forwarded handshake from a request gated by the parent."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-SVA-015'
SOURCE = """module slot(input wire clk, put, take, output logic full);
  always_ff @(posedge clk) begin
    if (take) full <= 0;
    else if (put) full <= 1;
  end
  a: assume property (@(posedge clk) take |-> full);
endmodule
module demo(input wire clk, put, request);
  wire full;
  wire take = request;
  slot u (.*);
endmodule
"""


class SeriesContractTest(CliTestCase):
    def inspect(self, text, expected=True):
        path = self.write(text)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        r = self.check(0, '--profile', 'tb', '--check', RULE, path)
        self.assertEqual(ids(r), [RULE] if expected else [])
        if expected:
            f, = r['findings']
            self.assertEqual(span(text.encode(), f['location']), 'take')
            self.assertEqual(f['evidence'], dict(childInput='take', childOutput='full',
                                                 instance='u', parentInput='request'))
            self.assertEqual(len(f['relatedLocations']), 3)
            self.assertEqual(f['severity'], 'advice')
            self.assertIn('demo.u', f['instances'])

    def test_input_forwarding(self):
        self.inspect(SOURCE)
        for connection in ('clk, put, request, full', '.take(request), .full, .clk, .put'):
            self.inspect(SOURCE.replace('  wire take = request;\n', '')
                         .replace('.*', connection))
        self.inspect(SOURCE.replace('wire take = request;', 'wire take; assign take = request;'))
        self.inspect(SOURCE.replace('|-> full', '|-> !full'))

    def test_guarded_request_and_other_properties(self):
        for old, new in [('= request;', '= request && full;'),
                         ('= request;', '= request & full;'),
                         ('wire take = request;', 'logic take; always_comb take = request;'),
                         ('|->', '|=>'), ('take |-> full', 'take |-> put'),
                         ('take |-> full', 'take && put |-> full'),
                         ('take |-> full', 'disable iff (put) take |-> full'),
                         ('assume', 'assert')]:
            with self.subTest(change=new):
                self.inspect(SOURCE.replace(old, new), False)

    def test_multiple_instances_do_not_share_connections(self):
        text = SOURCE.replace('slot u (.*);', '''wire status;
  slot gated(.clk, .put, .take(request && status), .full(status));
  slot u (.*);''')
        self.inspect(text)
        self.inspect(text.replace('  slot u (.*);', '').replace(
            '  wire status;', '  slot u (.*);\n  wire status;'))


if __name__ == '__main__':
    unittest.main()
