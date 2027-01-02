# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Constraints that fail or that weigh values in an unexpected way."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

INDEX = 'KL-RAND-007'
GUARD = 'KL-RAND-008'
WEIGHT = 'KL-RAND-009'
SIZE = 'KL-RAND-010'


class IssuesRandTest(SemanticsCase):
    def item(self, rule, body, count=0, outside=''):
        return self.lint(f'''module m;
  class part; rand int x; part next; function bit ok(); return x > 0; endfunction endclass
  {outside}
  class item;
    parameter int N = 1;
    {body}
  endclass
endmodule''', rule, count)

    def test_neighbor_outside_the_array(self):
        for array, constraint, element, index, variable in (
                ('int a[4]', 'foreach (a[i]) a[i] < a[i + 1];', 'a[i + 1]', 'i + 1', 'i'),
                ('int a[$]', 'foreach (a[i]) a[i] > a[i - 1];', 'a[i - 1]', 'i - 1', 'i'),
                ('int a[]', 'foreach (a[k]) a[1 + k] != a[k];', 'a[1 + k]', '1 + k', 'k'),
                ('int a[4]', 'foreach (a[i]) a[i+N] != a[i];', 'a[i+N]', 'i+N', 'i'),
                ('int a[3][4]', 'foreach (a[i, j]) a[i][j] != a[i][j - 1];', 'a[i][j - 1]',
                 'j - 1', 'j'),
                ('part a[4]', 'foreach (a[i]) a[i].x < a[i + 1].x;', 'a[i + 1]', 'i + 1', 'i'),
                ('int a[4]', 'foreach (a[i]) a[i] > 0 -> a[i + 1] > 0;', 'a[i + 1]', 'i + 1',
                 'i')):
            with self.subTest(constraint=constraint):
                source, (item,) = self.item(INDEX, f'rand {array}; constraint c {{ {constraint} }}', 1)
                self.assertEqual(item['evidence'],
                                 {'array': 'a', 'index': index, 'loopVariable': variable})
                self.assertEqual(span(source, item['location']), element)
                loop, = self.related(source, item)
                self.assertTrue(loop.startswith('a['))

    def test_index_with_a_guard(self):
        for array, constraint in (
                ('int a[4]', 'foreach (a[i]) if (i < 3) a[i] < a[i + 1];'),
                ('int a[$]', 'foreach (a[i]) i > 0 -> a[i] > a[i - 1];'),
                ('int a[$]', 'foreach (a[i]) i == 0 || a[i] > a[i - 1];'),
                ('int a[4]', 'foreach (a[i]) a[i] > (i > 0 ? a[i - 1] : 0);'),
                ('int a[4]', 'foreach (a[i]) if (i == 3) a[i] == 0; else a[i] < a[i + 1];'),
                ('int a[4]', 'foreach (a[i]) a[i] < a[(i + 1) % 4];'),
                ('bit [7:0] a[4]', 'foreach (a[i]) a[i][0] == 0;'),
                ('int a[4]; rand int b[8]', 'foreach (a[i]) a[i] == b[i + 1];')):
            with self.subTest(constraint=constraint):
                self.item(INDEX, f'rand {array}; constraint c {{ {constraint} }}')

    def test_inline_constraint(self):
        source = '''module m;
  class item; rand int a[4]; endclass
  item h = new;
  initial void'(h.randomize() with { foreach (a[i]) %s a[i] < a[i + 1]; });
endmodule'''
        self.lint(source % '', INDEX, 1)
        self.lint(source % 'if (i < 3)', INDEX)

    def test_null_handle_makes_the_constraint_false(self):
        for constraint, test in (
                ('p != null && p.x == x;', 'p != null'),
                ('null != p && x > p.x;', 'null != p'),
                ('x > 0 && p != null && p.x == x;', 'p != null'),
                ('(p != null) && p.ok();', 'p != null'),
                ('x == 1 -> p != null && p.x == 1;', 'p != null'),
                ('if (x > 0) { p != null && p.x == x; }', 'p != null')):
            with self.subTest(constraint=constraint):
                source, (item,) = self.item(
                    GUARD, f'rand int x; part p; constraint c {{ {constraint} }}', 1)
                self.assertEqual(item['evidence'], {'handle': 'p'})
                self.assertEqual(span(source, item['location']), test)
                declared, = self.related(source, item)
                self.assertTrue(declared.startswith('p;'))

    def test_handle_guard_that_removes_the_constraint(self):
        for constraint in ('if (p != null) p.x == x;', 'p != null -> p.x == x;',
                           'p == null || p.x == x;', 'soft p != null && p.x == x;',
                           'p != null && x > 0;', 'p != null;', 'x > 0 && x < 9;'):
            with self.subTest(constraint=constraint):
                self.item(GUARD, f'rand int x; part p; constraint c {{ {constraint} }}')

    def dist(self, items, count=0):
        return self.item(WEIGHT, f'rand int x; constraint c {{ x dist {{{items}}}; }}', count)

    def test_range_outweighs_the_other_item(self):
        for items, span_text, values, weight, total, other in (
                ('0 := 50, [1:255] := 50', '[1:255]', 255, 50, 12750, 50),
                ('0 := 9, [1:10] := 1', '[1:10]', 10, 1, 10, 9),
                ('[1:3] := 2, [8:9] :/ 3', '[1:3]', 3, 2, 6, 3),
                ('[0:99] := 1, [100:101] := 2', '[0:99]', 100, 1, 100, 2),
                ('0 := 8, [1:N+9] := 1', '[1:N+9]', 10, 1, 10, 8)):
            with self.subTest(items=items):
                source, (item,) = self.dist(items, 1)
                self.assertEqual(item['evidence'], {
                    'range': span_text, 'values': values, 'weight': weight,
                    'rangeWeight': total, 'otherWeight': other})
                self.assertEqual(span(source, item['location']), span_text)
                self.assertEqual(len(item['relatedLocations']), 1)

    def test_weights_in_the_written_order(self):
        for items in ('0 := 50, [1:255] :/ 50', '0 := 1, [1:255] := 2', '0 := 50, [1:10] := 1',
                      '[0:3] := 1, [4:255] := 1', '0 := 1, 1 := 1', '0 := 5, [1:1] := 5',
                      '[0:255] := 0, 9 := 1', '0, [1:255]', '[0:255] := 1',
                      '[10:12] := 1, 20 := 2, 30 := 5'):  # the range takes 3 of 10
            with self.subTest(items=items):
                self.dist(items)
        # A weight that changes at run time has no order to compare.
        self.item(WEIGHT, 'rand int x; int w; constraint c { x dist {0 := w, [1:255] := 1}; }')

    def test_size_without_an_upper_bound(self):
        for array, constraint in (('int a[]', 'a.size() > 0'), ('int a[$]', 'a.size() >= N'),
                                  ('int a[]', '0 < a.size()'), ('int a[]', 'a.size() != 0'),
                                  ('int a[$]', 'a.size > 2')):
            with self.subTest(array=array, constraint=constraint):
                source, (item,) = self.item(
                    SIZE, f'rand {array}; constraint c {{ {constraint}; foreach (a[i]) a[i] > 0; }}', 1)
                self.assertEqual(item['evidence'], {'array': 'a', 'bound': constraint})
                self.assertEqual(span(source, item['location']), constraint)
                declared, = self.related(source, item)
                self.assertTrue(declared.startswith('a['))

    def test_size_with_a_limit(self):
        for body in ('rand int a[]; constraint c { a.size() inside {[1:16]}; }',
                     'rand int a[]; constraint c { a.size() > 0; a.size() < 16; }',
                     'rand int a[]; constraint c { a.size() > 0; } constraint d { a.size() <= 9; }',
                     'rand int a[]; constraint c { a.size() == 4; }',
                     'rand int a[$:15]; constraint c { a.size() > 0; }',
                     'rand int a[]; rand int n; constraint c { a.size() > 0; n == a.size(); }',
                     'int a[]; rand int n; constraint c { a.size() > 0 -> n > 0; }',
                     'rand int a[]; constraint c { a.size() > 0 -> a[0] > 0; }',
                     'rand int a[]; constraint c { foreach (a[i]) a[i] > 0; }'):
            with self.subTest(body=body):
                self.item(SIZE, body)
        base = 'class base; rand int a[]; {} endclass class child extends base; {} endclass'
        low, high = ('constraint c { a.size() > 0; }', 'constraint d { a.size() < 9; }')
        self.lint('module m; ' + base.format(high, low) + ' endmodule', SIZE)
        self.lint('module m; ' + base.format('', low) + ' endmodule', SIZE, 1)


if __name__ == '__main__':
    unittest.main()
