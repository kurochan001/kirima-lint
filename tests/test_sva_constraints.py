# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check direct contradictions under matched, unconditional sampled assumptions."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

ANTECEDENT, COVER, CONFLICT = ('KL-SVA-005', 'KL-SVA-006', 'KL-SVA-007')
ALL = (ANTECEDENT, COVER, CONFLICT)
HEAD = 'module m(input logic clk, clk2, rst_n, a, b, c, input logic [2:0] vec);\n'
ASSUME = 'as_lock: assume property (@(posedge clk) !rst_n);'
ASSERT = 'ap_read: assert property (@(posedge clk) rst_n && a && (b || c) |=> b);'
TARGET = 'cp_read: cover property (@(posedge clk) a && rst_n && c);'
NORMAL = 'as_normal: assume property (@(posedge clk) rst_n);'


def opts(rules):
    return ('--profile', 'tb', *(item for rule in rules for item in ('--check', rule)))


class SvaConstraintsTest(CliTestCase):
    def inspect(self, *stmts, rules=ALL, expected=()):
        src = HEAD + '\n'.join(stmts) + '\nendmodule\n'
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        r = self.check(0, *opts(rules), path)
        self.assertCountEqual(ids(r), expected)
        for f in r['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['evidence']['clock'], 'posedge clk')
        return src, r['findings']

    def test_reset_lock(self):
        for op in ('|->', '|=>'):
            with self.subTest(op=op):
                text, findings = self.inspect(ASSERT.replace('|=>', op), TARGET, ASSUME,
                                              expected=(ANTECEDENT, COVER))
                items = {item['ruleId']: item for item in findings}
                for rule, target in ((ANTECEDENT, 'antecedent'), (COVER, 'cover')):
                    f = items[rule]
                    self.assertEqual(span(text.encode(), f['location']), 'rst_n')
                    evidence = dict(clock='posedge clk', target=target, forbidden=['rst_n'])
                    if rule == ANTECEDENT:
                        evidence['implication'] = op
                    self.assertEqual(f['evidence'], evidence)
                    self.assertEqual([r['line'] for r in f['relatedLocations']],
                                     [4, f['location']['line']])

    def test_forbidden_conjunction(self):
        mutex = 'assume property (@(posedge clk) !(rst_n && a && c));'
        superset = 'assert property (@(posedge clk) b && a && c && rst_n |-> c);'
        _, found = self.inspect(TARGET, mutex, superset, ASSERT, expected=(ANTECEDENT, COVER))
        for f in found:
            self.assertEqual(f['evidence']['forbidden'], ['rst_n', 'a', 'c'])
        self.inspect(TARGET.replace('&& c', '&& !c'), mutex)
        self.inspect(TARGET, 'assume property (@(posedge clk) !(rst_n && (a || c)));')
        self.inspect(TARGET, 'assume property (@(posedge clk) !(rst_n && vec[0]));')

    def test_conflicting_pair_suppresses_cascades(self):
        text, (finding,) = self.inspect(ASSERT, TARGET, NORMAL, ASSUME, expected=(CONFLICT,))
        self.assertEqual(span(text.encode(), finding['location']), '!rst_n')
        self.assertEqual(finding['evidence'], dict(clock='posedge clk', target='assumption',
                                                   forbidden=['!rst_n']))
        self.assertEqual(finding['relatedLocations'][0]['line'], 4)
        self.inspect(ASSERT, ASSUME, NORMAL, rules=(ANTECEDENT,), expected=(ANTECEDENT,))
        self.inspect(ASSUME, NORMAL, TARGET, rules=(COVER,), expected=(COVER,))
        for a, b in [('a && b', '!(b && a)'), ('!(b && a)', 'a && b')]:
            self.inspect(f'assume property (@(posedge clk) {a});',
                         f'assume property (@(posedge clk) {b});', expected=(CONFLICT,))

    def test_initial_conflict_is_conditional(self):
        guard = 'reg at_start = 1\'b1;'
        init = 'assume property (@(posedge clk) !at_start || !rst_n);'
        reset = 'assert property (@(posedge clk) !rst_n |=> !a);'
        src, found = self.inspect(guard, init, NORMAL, reset, expected=(CONFLICT, ANTECEDENT))
        f = next(item for item in found if item['ruleId'] == CONFLICT)
        self.assertEqual(f['evidence'], dict(clock='posedge clk', target='assumption',
                                             forbidden=['!rst_n'], initialOnly=True,
                                             initialGuard='at_start'))
        self.assertEqual(span(src.encode(), f['location']), '!rst_n')
        self.assertEqual(f['relatedLocations'][-1]['line'], 2)
        self.inspect(guard, init, ASSUME)
        self.inspect(guard, init, 'assume property (@(posedge clk) !at_start && rst_n);')
        self.inspect(guard, init, ASSERT, TARGET)
        self.inspect(guard, init, NORMAL.replace('posedge', 'negedge'))
        for marker in ['reg at_start;', "reg at_start = 1'b0;", "reg at_start = 1'bx;"]:
            self.inspect(marker, init, NORMAL)

    def test_events_and_boundaries(self):
        for stmt in (
            ASSUME.replace('posedge', 'negedge'), ASSUME.replace('clk', 'clk2'),
            ASSUME.replace('clk)', 'clk iff a)'),
            ASSUME.replace('!rst_n', 'disable iff (a) !rst_n'),
            ASSUME.replace('!rst_n', '!rst_n || !a'),
            ASSUME.replace('!rst_n', '!rst_n ##1 b'),
            'initial assume property (@(posedge clk) !rst_n);',
        ):
            with self.subTest(stmt=stmt):
                self.inspect(ASSERT, TARGET, stmt)
        self.inspect('default disable iff (b);', ASSERT, TARGET, ASSUME)
        self.inspect(ASSUME, 'assert property (@(posedge clk) (rst_n || a) |=> b);',
                     'assert property (@(posedge clk) a |-> rst_n);',
                     'cover property (@(posedge clk) rst_n ##1 b);',
                     'cover property (@(posedge clk) disable iff (b) rst_n);',
                     'assert property (@(posedge clk) rst_n ##1 b |=> c);',
                     'cover sequence (@(posedge clk) rst_n);')
        self.inspect(ASSUME, ASSERT.replace('rst_n', '!rst_n'), TARGET.replace('rst_n', '!rst_n'))

    def test_individual_options_and_other_instances(self):
        for rule in (ANTECEDENT, COVER):
            self.inspect(ASSUME, ASSERT, TARGET, rules=(rule,), expected=(rule,))
        src = (HEAD + ASSUME + '\nendmodule\n' + HEAD.replace('module m', 'module n') +
               ASSERT + '\n' + TARGET + '\nendmodule\n')
        self.assertEqual(ids(self.check(0, *opts(ALL), self.write(src))), [])


if __name__ == '__main__':
    unittest.main()
