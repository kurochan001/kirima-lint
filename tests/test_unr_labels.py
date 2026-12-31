# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Only compare named, side-effect-free cover predicates in one scope."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-COV-006'
OPTS = ('--profile', 'tb', '--check', RULE)
BODY = "en && (q == 2'd1)"
COVER = f'cover property (@(posedge clk) {BODY});'
FIRST = f'  cp_state: {COVER}'
SECOND = f'  cp_arc: {COVER}'


class UnrLabelsTest(CliTestCase):
    def inspect(self, lines, *rules):
        src = """module m(input logic clk, clk2, en, input logic [1:0] q, r);
  function logic sample(); return en; endfunction
""" + '\n'.join(lines) + '\nendmodule\n'
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, *OPTS, path)
        self.assertCountEqual(ids(report), rules)
        return [(span(src.encode(), f['location']), f) for f in report['findings']]

    def test_same_condition_distinct_labels(self):
        (site, f), = self.inspect([FIRST, SECOND.replace('q ==', '(q)==')], RULE)
        self.assertEqual(site, 'cp_arc')
        self.assertEqual(f['evidence'], dict(clock='posedge clk', firstLabel='cp_state',
                                             label='cp_arc'))
        self.assertEqual(f['relatedLocations'][0]['line'], 3)
        found = self.inspect([FIRST, SECOND, '  cp_third: ' + COVER], RULE, RULE)
        self.assertEqual([site for site, _ in found], ['cp_arc', 'cp_third'])
        self.assertTrue(all(x['evidence']['firstLabel'] == 'cp_state' for _, x in found))

    def test_distinct_observations(self):
        for other in [
            SECOND.replace('posedge', 'negedge'), SECOND.replace('clk', 'clk2'),
            SECOND.replace('q', 'r'), SECOND.replace('==', '!='), SECOND.replace("2'd1", "2'd2"),
            SECOND.replace('clk)', 'clk iff en)'), SECOND.replace(BODY, f'disable iff (!en) {BODY}'),
            SECOND.replace('cover', 'assert'), COVER, SECOND.replace(';', ' $display("hit");'),
            '  if (1) begin : generated\n' + SECOND + '\n  end',
        ]:
            with self.subTest(other=other):
                self.inspect([FIRST, other])

    def test_excluded_forms(self):
        for other in ('sample()', 'en ##1 en', "1'b1", 'disable iff (!en) q[0]'):
            with self.subTest(other=other):
                self.inspect([line.replace(BODY, other) for line in (FIRST, SECOND)])
        self.inspect(['  default disable iff (!en);', FIRST, SECOND])


if __name__ == '__main__':
    unittest.main()
