# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check port directions, channel association and the exact bypass expression."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

READY, STROBE = 'KL-RTL-043', 'KL-RTL-044'
OPTIONS = ('--profile', 'rtl', '--check', READY, '--check', STROBE)
CHANNEL = """module m(input logic wvalid, room, output logic wready);
  assign wready = !wvalid || room;
endmodule
"""
LANES = """module m(input logic [7:0] wstrb, input logic w_last, output logic [7:0] mask);
  assign mask = wstrb | {8{w_last}};
endmodule
"""


class DdrBusTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(report), list(expected))
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
        return [(span(src.encode(), f['location']), f['evidence']) for f in report['findings']]

    def test_channel_name_and_bypass(self):
        for channel in ('w', 's_axi_aw', 'ar', 'r', 'b'):
            valid, ready = channel.upper() + '_VALID', channel + 'ready'
            src = CHANNEL.replace('wvalid', valid).replace('wready', ready)
            src = src.replace('!' + valid + ' || room', 'room || !' + valid)
            with self.subTest(channel=channel):
                (site, evidence), = self.inspect(src, READY)
                self.assertEqual(site, '!' + valid)
                self.assertEqual(evidence, dict(valid=valid, ready=ready, channel=channel))

    def test_no_unconditional_bypass(self):
        for src in (CHANNEL.replace('||', '&&'), CHANNEL.replace('!wvalid', 'wvalid'),
                    CHANNEL.replace('wvalid', 'awvalid'), CHANNEL.replace('wready', 's_wready'),
                    CHANNEL.replace('wvalid, room', 'room').replace('assign', 'logic wvalid; assign'),
                    CHANNEL.replace('assign wready =', 'always_ff @(posedge room) wready <='),
                    CHANNEL.replace('!wvalid || room', 'room || (!wvalid && room)'),
                    CHANNEL.replace('output logic wready', 'output logic q')
                           .replace('assign', 'logic wready; assign q = wready; assign')):
            with self.subTest(src=src):
                self.inspect(src)

    def test_full_replication(self):
        for expr in ('wstrb | {8{w_last}}', '{8{w_last}} | wstrb'):
            src = LANES.replace('wstrb | {8{w_last}}', expr)
            (site, evidence), = self.inspect(src, STROBE)
            self.assertEqual(site, '{8{w_last}}')
            self.assertEqual(evidence, dict(last='w_last', strobe='wstrb', width=8))
        self.inspect(LANES.replace('wstrb', 'axi_WSTRB').replace('w_last', 'axi_WLAST'), STROBE)
        self.inspect(LANES.replace('input logic w_last', 'input logic x')
                     .replace('assign', 'logic w_last; assign w_last = x; assign'), STROBE)

    def test_lane_controls(self):
        for src in (LANES.replace('|', '&'), LANES.replace('w_last', 's_wlast'),
                    LANES.replace('wstrb', 'rstrb'), LANES.replace('w_last', 'enable'),
                    LANES.replace('{8{w_last}}', '{4{w_last, w_last}}'),
                    LANES.replace('{8{w_last}}', "{7'b0, w_last}"),
                    LANES.replace('input logic [7:0] wstrb, ', '')
                         .replace('assign', 'logic [7:0] wstrb; assign')):
            with self.subTest(src=src):
                self.inspect(src)


if __name__ == '__main__':
    unittest.main()
