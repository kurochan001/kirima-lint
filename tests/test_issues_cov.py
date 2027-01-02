# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Bins that ignored or illegal values leave empty."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

EMPTY = 'KL-COV-013'


class IssuesCovTest(SemanticsCase):
    def bins(self, body, count=0, declaration='logic [3:0] a;'):
        return self.lint(f'''module m(input logic clk, en);
  {declaration} parameter int TOP = 3;
  covergroup cg @(posedge clk);
    p: coverpoint a {{ {body} }}
  endgroup
  cg c = new;
endmodule''', EMPTY, count)

    def test_values_that_are_all_excluded(self):
        for body, name, excluded, kind in (
                ('bins low = {[0:3]}; bins high = {[4:15]}; ignore_bins skip = {[0:7]};',
                 'low', ['skip'], 'value'),
                ('bins low = {0, 2}; illegal_bins bad = {0, 1, 2};', 'low', ['bad'], 'value'),
                ('bins low[] = {[0:3]}; ignore_bins one = {[0:1]}; ignore_bins two = {[2:3]};',
                 'low', ['one', 'two'], 'value'),
                ('bins low = {[0:TOP]}; ignore_bins skip = {[0:TOP]};', 'low', ['skip'], 'value'),
                ('bins t = (1 => 2); bins u = (3 => 4); illegal_bins bad = (1 => 2);',
                 't', ['bad'], 'transition'),
                ('bins t = (1 => 2 => 3); ignore_bins skip = (2 => 3);', 't', ['skip'],
                 'transition')):
            with self.subTest(body=body):
                source, (item,) = self.bins(body, 1)
                self.assertEqual(item['evidence'],
                                 {'bin': name, 'kind': kind, 'excludedBy': excluded})
                self.assertEqual(span(source, item['location']), name)
                self.assertEqual([r.split()[0] for r in self.related(source, item)], excluded)

    def test_bins_with_something_left(self):
        for body in ('bins low = {[0:3]}; ignore_bins skip = {[0:2]};',
                     'bins low = {[0:3]}; ignore_bins one = {[0:1]}; ignore_bins two = {3};',
                     'bins low = {[0:3]}; ignore_bins skip = {[0:3]} iff (en);',
                     'bins low = {[0:3]}; ignore_bins skip = {[0:3]} with (item > 1);',
                     'bins low = {0}; wildcard ignore_bins skip = {4\'b00??};',
                     'bins other = default; ignore_bins skip = {[0:15]};',
                     'bins t = (1 => 2), (3 => 4); ignore_bins skip = (1 => 2);',
                     'bins t = (1 => 2 => 3); ignore_bins skip = (1 => 3);',
                     # An excluded value does not remove a transition (19.5.5).
                     'bins t = (1 => 2); ignore_bins skip = {[0:15]};',
                     'bins low = {[0:3]};', 'ignore_bins skip = {[0:3]};'):
            with self.subTest(body=body):
                self.bins(body)


if __name__ == '__main__':
    unittest.main()
