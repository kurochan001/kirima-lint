# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Opt-in, syntax-bounded experiments for clocked transfers."""
import unittest

from harness import CASES, CliTestCase, ids
from test_editor import span


TRANSFER = (CASES / 'transfer.sv').read_text()
RACE = 'KL-RTL-012'
RESET = (CASES / 'reset.sv').read_text()
PARTIAL = 'KL-RTL-013'


class SequentialTest(CliTestCase):
    def test_transfer(self):
        path = self.write(TRANSFER)
        self.assertTrue(self.check(0, path)['clean'])
        self.check(2, '--profile', 'tb', '--check', RACE, path)
        for language in ('en', 'ja'):
            r = self.check(0, '--check', RACE, '--lang', language, path)
            f, = r['findings']
            self.assertEqual(f['ruleId'], RACE)
            self.assertEqual(f['severity'], 'advice')
            self.assertFalse(r['clean'])
            self.assertEqual(f['evidence'], dict(clock='clk', edge='posedge', signal='stage',
                                                 readerTarget='q', readerAssignment='<=',
                                                 writerInput='d', writerAssignment='='))
            self.assertEqual(span(TRANSFER.encode(), f['location']), 'stage')
            self.assertEqual([p['line'] for p in f['relatedLocations']], [3, 3, 4, 2])

    def test_writer_order_and_reader_assignment(self):
        for edge in ('posedge', 'negedge'):
            for op in ('=', '<='):
                with self.subTest(edge=edge, reader=op):
                    lines = TRANSFER.replace('posedge', edge).replace('q <=', 'q ' + op).splitlines()
                    lines[2], lines[3] = lines[3], lines[2]
                    src = '\n'.join(lines) + '\n'
                    f, = self.check(0, '--check', RACE, self.write(src))['findings']
                    self.assertEqual(f['location']['line'], 3)
                    self.assertEqual(f['evidence']['edge'], edge)
                    self.assertEqual(f['evidence']['readerAssignment'], op)

    def test_unproven_transfer(self):
        for before, after in [
                ('stage = d', 'stage <= d'),
                ('stage = d', 'if (other) stage = d'),
                ('stage = d', 'stage = #1 d'),
                ('posedge clk) q', 'negedge clk) q'),
                ('posedge clk) q', 'posedge other) q'),
                ('posedge clk) q', 'posedge clk iff other) q'),
                ('posedge clk) q', 'posedge clk or posedge other) q'),
                ('q <= stage', 'q <= !stage'),
                ('stage = d;\n  always @(posedge clk) q <= stage;', 'begin stage = d; q <= stage; end'),
                ('q <= stage', 'q <= d')]:
            with self.subTest(new=after):
                s = TRANSFER.replace(before, after)
                self.assertEqual(ids(self.check(0, '--check', RACE, self.write(s))), [])

    def test_instances(self):
        src = TRANSFER + '''module top(input logic clk,d,other, output logic q0,q1);
pipeline a(clk,other,d,q0);
pipeline b(clk,other,d,q1);
endmodule
'''
        f, = self.check(0, '--check', RACE, self.write(src))['findings']
        self.assertEqual(set(f['instances']), {'top.a', 'top.b'})
        self.assertEqual(f['ruleId'], RACE)

    def test_partial_reset(self):
        path = self.write(RESET)
        self.assertTrue(self.check(0, path)['clean'])
        self.check(2, '--profile', 'tb', '--check', PARTIAL, path)
        for active_low in (True, False):
            for swapped in (True, False):
                src = RESET
                if swapped:
                    src = src.replace('posedge clk or negedge rst_n', 'negedge rst_n, posedge clk')
                if not active_low:
                    src = src.replace('negedge rst_n', 'posedge rst_n').replace('!rst_n', 'rst_n')
                with self.subTest(low=active_low, swapped=swapped):
                    f, = self.check(0, '--check', PARTIAL, self.write(src))['findings']
                    self.assertEqual(f['ruleId'], PARTIAL)
                    self.assertEqual(f['severity'], 'advice')
                    self.assertEqual(f['evidence'], dict(reset='rst_n', activeLow=active_low,
                                                         clock='clk', edge='posedge',
                                                         variable='q', assignedInReset=['valid']))
                    self.assertEqual(span(src.encode(), f['location']), 'q')
                    self.assertEqual([p['line'] for p in f['relatedLocations']], [3, 2, 1])

    def test_reset_multiple_registers(self):
        src = RESET.replace('q, valid', 'q, q2, valid').replace('q <= d;', 'q <= d; q2 <= d;')
        f = self.check(0, '--check', PARTIAL, '--lang', 'ja', self.write(src))['findings']
        self.assertEqual([x['evidence']['variable'] for x in f], ['q', 'q2'])
        src = src.replace("valid <= 1'b0;", "begin valid <= 1'b0; q <= 1'b0; end")
        one, = self.check(0, '--check', PARTIAL, self.write(src))['findings']
        self.assertEqual(one['evidence']['variable'], 'q2')
        self.assertEqual(one['evidence']['assignedInReset'], ['valid', 'q'])

    def test_named_reset_value(self):
        for value, count in [("1'b0", 1), ("1'bx", 0)]:
            with self.subTest(value=value):
                src = RESET.replace('  always_ff', f'  localparam logic INIT = {value};\n  always_ff')
                src = src.replace("valid <= 1'b0", 'valid <= INIT')
                self.assertEqual(ids(self.check(0, '--check', PARTIAL, self.write(src))),
                                 [PARTIAL] * count)

    def test_reset_controls(self):
        for before, after in [
                ("valid <= 1'b0;", "begin valid <= 1'b0; q <= 1'b0; end"),
                (' or negedge rst_n', ''),
                ('always_ff', 'always'),
                ('q <= d;', 'if (d) q <= d;'),
                ('q <= d;', 'q <= q;'),
                ('q <= d;', 'q <= #1 d;'),
                ('!rst_n', 'rst_n'),
                ('!rst_n', '!rst_n && !d'),
                ("1'b0", "1'bx"),
                ("1'b0", 'd'),
                ("valid <= 1'b0", '')]:
            with self.subTest(change=after):
                src = RESET.replace(before, after)
                self.assertEqual(ids(self.check(0, '--check', PARTIAL, self.write(src))), [])


if __name__ == '__main__':
    unittest.main()
