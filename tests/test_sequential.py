# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Opt-in, syntax-bounded experiments for clocked transfers."""
import unittest

from harness import CASES, CliTestCase, ids
from test_editor import span


TRANSFER = (CASES / 'transfer.sv').read_text()
RACE = 'KL-RTL-012'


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


if __name__ == '__main__':
    unittest.main()
