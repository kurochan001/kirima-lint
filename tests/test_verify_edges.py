# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Test edge races and constant-delay setup checks on resolved SV designs."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RACE, RESET, SETUP = 'KL-TB-021', 'KL-TB-023', 'KL-TB-024'
HANDSHAKE = """module demo(input logic clk, output logic accepted);
  int ticks = 0;
  wire ready = ticks % 4 != 0;
  always @(posedge clk) ticks = ticks + 1;
  always @(posedge clk) accepted <= ready;
endmodule
"""
CHILD = """module receiver(input logic clock, gate, output logic sampled);
  always @(posedge clock) if (gate) sampled <= 1;
endmodule
module demo(input logic clk, output logic accepted);
  int ticks = 0;
  wire permit = ticks % 3 != 0;
  wire ready;
  assign ready = permit && !accepted;
  always @(posedge clk) ticks++;
  receiver dut(.clock(clk), .gate(ready), .sampled(accepted));
endmodule
"""
RELEASE = """module demo(input logic clk, output logic active);
  logic rst_n = 0;
  initial begin
    repeat (4) @(posedge clk);
    rst_n = 1;
  end
  always @(posedge clk) begin
    if (!rst_n) active <= 0;
    else active <= 1;
  end
endmodule
"""
SCHEDULE = """`timescale 1ns/1ps
module demo_sample(input wire clk, data);
  specify
    $setup(data, posedge clk, 3);
  endspecify
endmodule
module demo;
  logic clk, data;
  demo_sample dut(clk, data);
  initial begin
    clk = 0;
    data = 0;
    #4 data = 1;
    #1 clk = 1;
  end
endmodule
"""


class VerifyEdgesTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', RACE, '--check', RESET,
                            '--check', SETUP, path)
        self.assertEqual(ids(report), list(expected))
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_continuous_path(self):
        for code in (HANDSHAKE, HANDSHAKE.replace('wire ready =', 'wire ready; assign ready ='),
                     HANDSHAKE.replace('ticks = ticks + 1', 'ticks += 1'), CHILD):
            with self.subTest(code=code):
                (site, evidence), = self.inspect(code, RACE)
                self.assertEqual(site, 'ticks')
                self.assertEqual(evidence, dict(edge='posedge clk', variable='ticks', sampled='ready'))

        # A zero stall period breaks the path from the counter to the child.
        masked = CHILD.replace('  wire permit = ticks % 3 != 0;', """  localparam int DELAY = 2;
  wire permit = DELAY == 0 || ticks % (DELAY + 1) == DELAY;""")
        self.inspect(masked, RACE)
        self.inspect(masked.replace('DELAY = 2', 'DELAY = 0'))

    def test_no_same_edge_path(self):
        for code in (HANDSHAKE.replace('ticks = ticks', 'ticks <= ticks'),
                     HANDSHAKE.replace('posedge clk) accepted', 'negedge clk) accepted'),
                     HANDSHAKE.replace('wire ready =', 'logic ready ='),
                     HANDSHAKE.replace('ticks % 4 != 0', "1'b1 ? 1'b0 : ticks % 4 != 0"),
                     HANDSHAKE.replace('ticks = ticks', "if (1'b0) ticks = ticks"),
                     HANDSHAKE.replace('accepted <= ready;', '#1 accepted <= ready;'),
                     HANDSHAKE.replace('ticks = ticks + 1;', 'ticks = #1 ticks + 1;'),
                     CHILD.replace('posedge clock', 'negedge clock'),
                     CHILD.replace('.gate(ready)', '.gate(!ready)'),
                     CHILD.replace('assign ready', 'assign #1 ready')):
            with self.subTest(code=code):
                self.inspect(code)

    def test_selected_bits(self):
        src = """module demo(input logic clk, idle, output logic q);
  localparam int HIGH = 1;
  int ticks = 0;
  wire [1:0] status = {idle, ticks[0]};
  wire [1:0] copy = status;
  wire [0:1] swapped = {idle, ticks[0]};
  wire [3:0] wide = {{idle, ticks[1]}, 2'(idle)};
  wire [1:0] sum = {idle, ticks[0]} + 2'd1;
  always @(posedge clk) ticks = ticks + 1;
  always @(posedge clk) q <= READ;
endmodule
"""
        for read in ('status[1]', 'status[HIGH]', 'copy[1]', 'swapped[0]', 'wide[3]', '|wide[1:0]',
                     '$bits(status) == 2'):
            with self.subTest(read=read):
                self.inspect(src.replace('READ', read))
        for read in ('status[0]', '|status', 'status[idle]', 'copy[0]', 'swapped[1]', 'wide[2]',
                     '|wide[2:1]', 'sum[1]'):
            with self.subTest(read=read):
                (site, evidence), = self.inspect(src.replace('READ', read), RACE)
                self.assertEqual(site, 'ticks')
                self.assertEqual(evidence['sampled'], read.strip('|').split('[')[0])

    def test_reset_guard(self):
        for code in (RELEASE, RELEASE.replace('repeat (4) @(posedge clk);', '@(posedge clk)'),
                     RELEASE.replace('repeat (4) ', ''),
                     RELEASE.replace('posedge clk) begin', 'posedge clk or negedge rst_n) begin'),
                     RELEASE.replace('if (!rst_n) active', 'if (!rst_n) #1 active'),
                     RELEASE.replace('!rst_n', "rst_n == 1'b0")):
            with self.subTest(code=code):
                (site, evidence), = self.inspect(code, RESET)
                self.assertEqual(site, 'rst_n')
                self.assertEqual(evidence, dict(edge='posedge clk', reset='rst_n', activeLow=True))

    def test_active_high_reset_through_child(self):
        code = """module receiver(input wire clock, reset, output logic accept);
  always_ff @(posedge clock) if (reset) accept <= 0; else accept <= 1;
endmodule
module demo(input wire clk, output wire active);
  logic rst = 1;
  initial @(posedge clk) rst = 0;
  receiver dut(clk, rst, active);
endmodule
"""
        (site, evidence), = self.inspect(code, RESET)
        self.assertEqual(site, 'rst')
        self.assertEqual(evidence, dict(edge='posedge clk', reset='rst', activeLow=False))
        self.inspect(code.replace('initial @(posedge', 'initial @(negedge'))

    def test_no_reset_release_race(self):
        for code in (RELEASE.replace('rst_n = 1;', 'rst_n <= 1;'),
                     RELEASE.replace('rst_n = 1;', 'rst_n = 0;'),
                     RELEASE.replace('rst_n = 1;', '#1 rst_n = 1;'),
                     RELEASE.replace('repeat (4) @(posedge', 'repeat (4) @(negedge'),
                     RELEASE.replace('rst_n', 'enable'),
                     RELEASE.replace('if (!rst_n)', 'if (rst_n)')):
            with self.subTest(code=code):
                self.inspect(code)

    def test_setup_changes(self):
        code = SCHEDULE.replace('#1 clk = 1;', '''#1 clk = 1;
    #1 clk = 0;
    #4 data = 0;
    #1 clk = 1;
    #1 $finish;''')
        findings = self.inspect(code, SETUP, SETUP)
        for (site, evidence), t in zip(findings, (4, 10)):
            self.assertEqual(site, 'clk')
            self.assertEqual(evidence, dict(instance='dut', clock='clk', data='data', edge='posedge',
                                            timeUnit='1ns', dataTime=t, clockTime=t + 1,
                                            actual=1, required=3))
        self.inspect(code.replace('$setup(data', '$setup(negedge data'), SETUP)
        self.inspect(code.replace('posedge clk', 'negedge clk'), SETUP)

    def test_setup_controls(self):
        for code in (SCHEDULE.replace('#1 clk', '#3 clk'),
                     SCHEDULE.replace('posedge clk', 'negedge clk'),
                     SCHEDULE.replace('data = 1;', 'data = 0;'),
                     SCHEDULE.replace('data = 1;', 'data <= 1;'),
                     SCHEDULE.replace('demo_sample dut(clk, data);', 'demo_sample dut(clk, !data);'),
                     SCHEDULE.replace('module demo;', '`timescale 1us/1ns\nmodule demo;'),
                     SCHEDULE.replace('#4 data', '#4.1 data'),
                     SCHEDULE.replace('#1 clk', '#0 clk'),
                     SCHEDULE.replace('demo_sample dut(clk, data);', 'demo_sample dut(clk, data); initial #6 data = 0;'),
                     SCHEDULE.replace('$setup(data', '$setup(negedge data')):
            with self.subTest(code=code):
                self.inspect(code)


if __name__ == '__main__':
    unittest.main()
