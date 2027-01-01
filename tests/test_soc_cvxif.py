# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""CV-X-IF ready is independent of whether an instruction is accepted."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-TB-029'
CORE = """typedef struct packed {
  logic compressed_ready, issue_ready, register_ready;
  logic accept;
} response_t;
module cpu(output logic cvxif_req_o, input response_t cvxif_resp_i);
  assign cvxif_req_o = 1'b1;
endmodule
"""
INSTANCE = "cpu dut(.cvxif_req_o(), .cvxif_resp_i('0));"
REJECT = "'{compressed_ready:1'b1, issue_ready:1'b1, register_ready:1'b1, default:'0}"


class CvxifTest(CliTestCase):
    def inspect(self, source, hits):
        path = self.write(source)
        args = ('--profile', 'tb')
        # Preserve slang's separate warning for an explicitly open named output.
        warnings = ['slang/empty-output-connection'] if '_o()' in source or 'custom_req()' in source else []
        code = int(bool(warnings))
        self.assertEqual(ids(self.check(code, *args, path)), warnings)
        report = self.check(code, *args, '--check', RULE, path)
        self.assertEqual([rule for rule in ids(report) if rule != RULE], warnings)
        findings = [f for f in report['findings'] if f['ruleId'] == RULE]
        self.assertEqual([f['ruleId'] for f in findings], [RULE] * hits)
        return findings

    def test_tieoff(self):
        for value in ["'0", "4'b0000", "'{default:'0}", 'Disabled']:
            with self.subTest(value=value):
                src = CORE + "module top; localparam response_t Disabled = '0;\n"
                src += INSTANCE.replace("'0", value) + '\nendmodule\n'
                item, = self.inspect(src, 1)
                self.assertEqual(span(src.encode(), item['location']), value)
                self.assertEqual(item['severity'], 'advice')
                self.assertEqual(item['evidence'], dict(requestPort='cvxif_req_o',
                                 responsePort='cvxif_resp_i', compressedReady=False, issueReady=False))
                self.assertEqual(len(item['relatedLocations']), 2)

    def test_signals_and_controls(self):
        src = CORE + 'module top(input response_t rsp); wire request;\n' + INSTANCE + '\nendmodule\n'
        for change in [src.replace("'0", REJECT), src.replace("'0", "rsp"),
                       src.replace("'0", "'x"), src.replace("'0", "4'b00x0"),
                       src.replace('cvxif_req_o()', 'cvxif_req_o(request)'),
                       src.replace('cvxif_req_o', 'custom_req'),
                       src.replace('cvxif_resp_i', 'custom_rsp'),
                       src.replace('issue_ready', 'other_ready'),
                       src.replace('input response_t cvxif_resp_i', 'input logic [3:0] cvxif_resp_i')]:
            with self.subTest(change=change):
                self.inspect(change, 0)

    def test_constant_per_instance(self):
        source = CORE + """module wrapper #(parameter response_t R = '0);
  cpu dut(.cvxif_req_o(), .cvxif_resp_i(R));
endmodule
module top;
  wrapper disabled();
  wrapper #(.R('1)) enabled();
endmodule
"""
        item, = self.inspect(source, 1)
        self.assertEqual(span(source.encode(), item['location']), 'R')


if __name__ == '__main__':
    unittest.main()
