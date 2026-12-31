# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Time precision in monitors and cycle-based memory models."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

CAST, EQUALITY, DELAY = 'KL-TB-014', 'KL-TB-015', 'KL-TB-016'
RULES = (CAST, EQUALITY, DELAY)
HEADER = """module m;
  timeunit 1ps;
  timeprecision 1ps;
  localparam real SCALE = 1000.0;
  realtime target, period, divisor;
  longint now, previous;
"""
ROUND_TRIP = "longint'($realtime / 1000.0 * 1000.0)"
IMPLICIT_REAL = ['slang/int-float-conv', 'slang/arith-op-mismatch']


class DdrTimeTest(CliTestCase):
    def inspect(self, stmt, expected=None, *, rules=RULES, diagnostics=()):
        src = HEADER + '  ' + stmt + '\nendmodule\n'
        path = self.write(src)
        options = [arg for rule in rules for arg in ('--check', rule)]
        exit_code = int(bool(diagnostics))
        baseline = self.check(exit_code, '--profile', 'tb', path)
        self.assertCountEqual(ids(baseline), diagnostics)
        report = self.check(exit_code, '--profile', 'tb', *options, path)
        self.assertCountEqual(ids(report), [*diagnostics, *([expected] if expected else [])])
        if expected:
            f, = [f for f in report['findings'] if f['ruleId'] == expected]
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 2)
            self.assertNotIn('remedies', f)
            return span(src.encode(), f['location']), f['evidence']

    def test_integral_round_trip(self):
        for body in [f'initial now = {ROUND_TRIP};',
                     f'function automatic longint sample(); return {ROUND_TRIP}; endfunction',
                     f'initial begin automatic longint t = {ROUND_TRIP}; end']:
            with self.subTest(body=body):
                site, ev = self.inspect(body, CAST)
                self.assertEqual(site, ROUND_TRIP)
                self.assertEqual(ev, dict(castWidth=64, divisor=1000.0))
        self.inspect("initial now = longint'($realtime / SCALE * SCALE);", CAST)
        self.inspect(f'initial now = {ROUND_TRIP};', rules=[DELAY, EQUALITY])

    def test_other_conversions(self):
        for expr in ('$time', '$realtime', 'target / 1000.0 * 1000.0', '$realtime / 1000.0',
                     '$realtime / 1000.0 * 100.0', '$realtime / divisor * divisor',
                     '$realtime / 1.0 * 1.0', '($realtime / 1000.0 + 1.0) * 1000.0'):
            with self.subTest(expr=expr):
                self.inspect(f"initial now = longint'({expr});")
        self.inspect('initial target = $realtime / SCALE * SCALE;')

    def test_exact_comparison(self):
        for predicate, op, side in (
            ('target / 1000.0 != $realtime / 1000.0', '!=', 'right'),
            ('$realtime / SCALE == target', '==', 'left'),
        ):
            with self.subTest(predicate=predicate):
                site, ev = self.inspect(f'initial if ({predicate}) now = 0;', EQUALITY)
                self.assertEqual(site, op)
                self.assertEqual(ev, dict(operator=op, timeOperand=side, divisor=1000.0))
        self.inspect('initial if (previous / 1000.0 != $realtime / 1000.0) now = 0;',
                     EQUALITY, diagnostics=IMPLICIT_REAL)

    def test_other_predicates(self):
        for predicate in ('target == period', 'target > $realtime / 1000.0', '$realtime == 0.0',
                          '$realtime / SCALE == 0.0', 'target != $realtime',
                          'target != $realtime / divisor', 'previous != longint\'($time)'):
            with self.subTest(predicate=predicate):
                self.inspect(f'initial if ({predicate}) now = 0;')

    def test_relative_real_delay(self):
        for expr, scale in [('target - $realtime', 1.0),
                            ('(target / SCALE + period / 16.0 - $realtime / SCALE) * SCALE',
                             1000.0)]:
            with self.subTest(expr=expr):
                site, ev = self.inspect(f'initial #({expr}) now = 0;', DELAY)
                self.assertEqual(site, '-')
                self.assertEqual(ev, dict(divisor=scale, multiplier=scale))
        self.inspect('initial #((previous / 1000.0 + period + 1.0e-7 - $realtime / 1000.0)'
                     ' * 1000.0) now = 0;', DELAY, diagnostics=IMPLICIT_REAL)

    def test_other_delays(self):
        for expr in ('target + $realtime', 'target - period', 'target', '10ps',
                     'previous - longint\'($time)', '$realtime - period'):
            with self.subTest(expr=expr):
                self.inspect(f'initial #({expr}) now = 0;')
        self.inspect('initial period = target - $realtime;')


if __name__ == '__main__':
    unittest.main()
