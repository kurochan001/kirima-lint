# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Exercise bit-accurate feedback paths and the W2 memory responder shape."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

LOOP, GRANT = 'KL-RTL-051', 'KL-RTL-052'
BITS = """module demo(output wire [3:0] y);
  assign y = {3'd0, y[2:0] == 3'd0};
endmodule
"""
PORT = """module demo(input wire clk, req, output wire gnt, output logic rvalid);
  logic pending;
  assign gnt = 1'b1;
  always_ff @(posedge clk) begin
    if (pending) begin
      pending <= 1'b0;
      rvalid <= 1'b0;
    end else if (req) begin
      pending <= 1'b1;
      rvalid <= 1'b1;
    end else rvalid <= 1'b0;
  end
endmodule
"""
HARNESS = """module initiator(input wire send, instr_gnt_i, instr_rvalid_i, output wire instr_req_o);
  assign instr_req_o = send;
endmodule
module wrapper(input wire clk, rst_n, send);
  wire want;
  logic busy, valid;
  initiator dut(.send(send), .instr_req_o(want), .instr_gnt_i(1'b1), .instr_rvalid_i(valid));
  always @(posedge clk) begin
    if (!rst_n) begin
      busy <= 0;
      valid <= 0;
    end else if (busy) begin
      busy <= 0;
      valid <= 0;
    end else if (want) begin
      busy <= 1;
      valid <= 1;
    end else valid <= 0;
  end
endmodule
"""


class SeriesRtlTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, '--profile', 'rtl', '--check', LOOP, '--check', GRANT, path)
        self.assertEqual(ids(report), list(expected))
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_bit_cycle(self):
        for bounds, read, no_loop, index in [('3:0', '2:0', '3:1', 0), ('0:3', '1:3', '0:2', 3),
                                              ('9:6', '8:6', '9:7', 6)]:
            with self.subTest(bounds=bounds):
                code = BITS.replace('3:0', bounds).replace('2:0', read)
                (site, ev), = self.inspect(code, LOOP)
                self.assertEqual(site, f'y[{read}]')
                self.assertEqual(ev, dict(signal='y', bit=index, cycleLength=1))
                self.inspect(code.replace(read, no_loop))

    def test_multiple_assignments(self):
        code = """module demo(input wire a, output wire [2:0] y);
  assign y[0] = a;
  assign y[1] = ~y[2];
  assign y[2] = y[1] ^ a;
endmodule"""
        (site, ev), = self.inspect(code, LOOP)
        self.assertEqual(site, 'y[1]')
        self.assertEqual(ev, dict(signal='y', bit=1, cycleLength=2))
        self.inspect(code.replace('~y[2]', '~y[0]'))
        self.inspect("module m; wire a,b; assign a = ~b; assign b = a; endmodule", LOOP)
        self.inspect("module m; wire [3:0] y; assign y = y + 4'd1; endmodule", LOOP)

    def test_not_feedback(self):
        for expr in ("{y[2:0], 1'b1}", "y << 1", "y & 4'd0", "y | 4'hf"):
            with self.subTest(expr=expr):
                self.inspect(BITS.replace("{3'd0, y[2:0] == 3'd0}", expr))
        self.inspect(BITS.replace('assign y', 'assign #1 y'))
        self.inspect("module m; wire [3:0] y; assign y = 1'b0 ? y : 4'b0; endmodule")
        self.inspect("module m(input wire clk, output logic y); always_ff @(posedge clk) y<=~y; endmodule")

    def test_constant_masks(self):
        for op, force, passthrough in [('&', '0', '1'), ('|', '1', '0'),
                                       ('&&', '0', '1'), ('||', '1', '0')]:
            with self.subTest(op=op):
                src = f"module m; localparam logic MASK={force}; wire a; assign a=a {op} MASK; endmodule"
                self.inspect(src)
                self.inspect(src.replace('MASK=' + force, 'MASK=' + passthrough), LOOP)
        self.inspect("module m; wire a; assign a = a & (1'b0 | 1'b0); endmodule")

    def test_wildcard_feedback(self):
        for op in ('==?', '!=?'):
            with self.subTest(op=op):
                src = BITS.replace("== 3'd0", op + " 3'b00?")
                self.inspect(src)
                self.inspect(src.replace('00?', '00x'))
                self.inspect(src.replace('00?', '0?0'), LOOP)

    def test_delayed_net(self):
        self.inspect("module m; wire #2 a; assign a = !a; endmodule")
        self.inspect("module m; wire #2 a; wire b; assign a = !b; assign b = a; endmodule")

    def test_admission_without_backpressure(self):
        for grant in ("1'b1", "req"):
            with self.subTest(grant=grant):
                code = PORT.replace("gnt = 1'b1", "gnt = " + grant)
                (site, ev), = self.inspect(code, GRANT)
                self.assertEqual(site, grant)
                self.assertEqual(ev, dict(request='req', responseValid='rvalid', pending='pending'))

    def test_initiator_port_bindings(self):
        (site, ev), = self.inspect(HARNESS, GRANT)
        self.assertEqual(site, "1'b1")
        self.assertEqual(ev, dict(request='want', responseValid='valid', pending='busy'))
        self.inspect(HARNESS.replace('instr_gnt_i', 'data_gnt_i'))
        self.inspect(HARNESS.replace("instr_gnt_i(1'b1)", 'instr_gnt_i(!busy)'))
        self.inspect(HARNESS.replace('if (want)', 'if (send)'))
        corrected = HARNESS[:HARNESS.index('    end else if (busy)')] + """    end else begin
      valid <= want;
    end
  end
endmodule"""
        self.inspect(corrected)

    def test_responder_controls(self):
        for src in (PORT.replace("gnt = 1'b1", "gnt = !pending"),
                    PORT.replace("gnt = 1'b1", "gnt = 1'b0"),
                    PORT.replace("rvalid <= 1'b1", "rvalid <= 1'b0"),
                    PORT.replace("pending <= 1'b1", "pending <= req"),
                    PORT.replace("if (pending)", "if (!pending)"),
                    PORT.replace("gnt", "aux_gnt"),
                    PORT.replace("rvalid <= 1'b1", "if (clk) rvalid <= 1'b1")):
            with self.subTest(src=src):
                self.inspect(src)


if __name__ == '__main__':
    unittest.main()
