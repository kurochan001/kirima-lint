# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CASES, CliTestCase, ids


CROSS = (CASES / 'cross.sv').read_text()
RULE = 'KL-COV-001'
ARGS = ('--profile', 'tb', '--check', RULE)


class CoverageTest(CliTestCase):
    def test_opt_in(self):
        path = self.write(CROSS)
        self.assertTrue(self.check(0, '--profile', 'tb', path)['clean'])
        self.check(2, '--profile', 'rtl', '--check', RULE, path)
        for lang in ('ja', 'en'):
            r = self.check(0, *ARGS, '--lang', lang, path)
            self.assertEqual(ids(r), [RULE])
            self.assertFalse(r['clean'])
            f, = r['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['confidence'], 'medium')
            self.assertEqual(f['location']['line'], 6)
            self.assertEqual([loc['line'] for loc in f['relatedLocations']], [4, 13, 5, 14])
            self.assertEqual(f['evidence']['axes'], [
                dict(coverpoint='a', variable='x', generator='$urandom_range'),
                dict(coverpoint='b', variable='y', generator='$urandom_range')])

    def test_generators(self):
        for call in ['$urandom()', '$urandom_range(3, 1)', '$urandom_range(0, 3)']:
            with self.subTest(call=call):
                path = self.write(CROSS.replace('$urandom_range(3)', call))
                self.assertEqual(ids(self.check(0, *ARGS, path)), [RULE])
        src = CROSS + 'module tb; samples first(); samples second(); endmodule\n'
        f, = self.check(0, *ARGS, self.write(src))['findings']
        self.assertEqual(set(f['instances']), {'tb.first', 'tb.second'})

    def quiet(self, changes):
        for old, new in changes:
            with self.subTest(change=new):
                self.assertIn(old, CROSS)
                r = self.check(0, *ARGS, self.write(CROSS.replace(old, new)))
                self.assertEqual(ids(r), [])

    def test_unsupported_drivers(self):
        self.quiet([
            ('y = $urandom_range(3);', 'y = 0;'),
            ('y = $urandom_range(3);', 'y = $urandom_range(x);'),
            ('y = $urandom_range(3);', 'y = $urandom_range(2, 2);'),
            ('y = $urandom_range(3);', 'y = $urandom_range(0);'),
            ('int unsigned x, y;', 'int unsigned x, y = 0;'),
            ('cg = new;', 'cg = new; y = 1;'),
            ('cg.sample();', 'y++; cg.sample();'),
            ('cg.sample();', 'y[1] = 1; cg.sample();'),
            ('cg.sample();', 'samples.y = 2; cg.sample();'),
            ('pairs cg;', 'pairs cg; initial force y = 3;'),
            ('pairs cg;', 'pairs cg; initial y = 3;'),
            ('pairs cg;', 'pairs cg; task set_y; y = 3; endtask initial set_y();'),
            ('endmodule', 'endmodule\nmodule tb; samples s(); initial s.y = 42; endmodule'),
        ])
        src = CROSS.replace('int unsigned x, y;', 'function automatic int unsigned next_y(); '
                            'return $urandom_range(3); endfunction\n  int unsigned x, y;')
        path = self.write(src.replace('y = $urandom_range(3);', 'y = next_y();'))
        self.assertEqual(ids(self.check(0, *ARGS, path)), [])

    def test_explicit_bins_gates_and_expressions(self):
        self.quiet([
            ('cross a, b;', 'cross a, b { bins corners = binsof(a) intersect {0,3}; }'),
            ('coverpoint x;', 'coverpoint x { bins low = {0}; }'),
            ('coverpoint y;', 'coverpoint y iff (x == 3);'),
            ('cross a, b;', 'cross a, b iff (x == 3);'),
            ('covergroup pairs;', 'covergroup pairs @(x);'),
            ('coverpoint y;', 'coverpoint y + x;'),
            ('coverpoint y;', 'coverpoint x;'),
            ('a: coverpoint x;\n    b: coverpoint y;\n    xy: cross a, b;', 'xy: cross x, y;'),
        ])


if __name__ == '__main__':
    unittest.main()
