# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""The pinned formal fork can defer a decision beyond its deciding sample."""
import unittest

from harness import CliTestCase, ROOT, ids
from test_editor import span

RULE = 'KL-SVA-012'
CONFIG = ROOT / 'examples' / 'sva-formal.toml'
OPTIONS = ('--profile', 'tb', '--check', RULE)


def source(body, *, kind='assert', event='posedge clk', disable='!rst_n', name='m'):
    guard = f'disable iff ({disable}) ' if disable else ''
    return f'''module {name}(input logic clk, a, b, c, rst_n);
  {kind} property (@({event}) {guard}{body});
endmodule
'''


class SvaFormalTest(CliTestCase):
    def inspect(self, body, shape, early, last, *, kind='assert', event='posedge clk',
                disable='!rst_n'):
        text = source(body, kind=kind, event=event, disable=disable)
        path = self.write(text)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        r = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(r), [RULE])
        f, = r['findings']
        self.assertEqual(f['severity'], 'advice')
        self.assertEqual(span(text.encode(), f['location']), f'disable iff ({disable})')
        self.assertEqual(f['evidence'], dict(clock=event, disableSignal='rst_n', kind=kind,
                                             earlyOffset=early, lastOffset=last, shape=shape,
                                             svlang='6c25f24'))
        self.assertEqual([p['line'] for p in f['relatedLocations']], [2, 1])
        self.assertIn('6c25f24', f['message'])
        self.assertNotIn('remedies', f)
        return f

    def test_seven_rewrite_families(self):
        # These are the seven shapes probed by kirimasim-formal-tests/disable_check.py.
        for body, shape, early, last in (
            ('a ##1 b', 'requiredSequence', 0, 1),
            ('(a || b) ##2 (b || c)', 'requiredSequence', 0, 2),
            ('a |-> b ##1 c', 'requiredSequence', 0, 1),
            ('a |-> b ##1 c ##1 b', 'requiredSequence', 0, 2),
            ('a ##[1:2] b |-> c', 'boundedRange', 1, 2),
            ('first_match(a ##[1:2] b) |-> c', 'firstMatch', 1, 2),
            ('if (a) b else (nexttime c)', 'ifNexttime', 0, 1),
        ):
            with self.subTest(body=body):
                self.inspect(body, shape, early, last)
                unguarded = self.write(source(body, disable=None))
                self.assertEqual(ids(self.check(0, *OPTIONS, unguarded)), [])

    def test_cover_early_hit(self):
        for body, shape in (
            ('a ##[1:2] b', 'boundedRange'),
            ('a ##[1:2] b ##0 c', 'boundedRange'),
            ('(first_match(a ##[1:2] b)) ##0 c', 'firstMatch'),
        ):
            with self.subTest(body=body):
                f = self.inspect(body, shape, 1, 2, kind='cover')
                self.assertIn('cover hit', f['message'])
        # A failed intermediate term in a fixed chain cannot be a cover hit.
        for body in ('a ##1 b', 'a ##0 b ##1 c', 'a ##1 b ##1 c', 'a ##[1:1] b'):
            with self.subTest(body=body):
                path = self.write(source(body, kind='cover'))
                self.assertEqual(ids(self.check(0, *OPTIONS, path)), [])

    def test_nonoverlapped_offsets_and_localization(self):
        self.inspect('a |=> b ##2 c', 'requiredSequence', 1, 3)
        self.inspect('a ##[2:4] b |=> c', 'boundedRange', 3, 5)
        f = self.inspect('a |=> ##2 b ##3 c', 'requiredSequence', 3, 6,
                         disable='rst_n', event='negedge clk')
        ja, = self.check(0, *OPTIONS, '--lang', 'ja', 'input.sv')['findings']
        self.assertNotEqual(f['message'], ja['message'])
        for key in ('location', 'evidence', 'severity', 'fingerprint'):
            self.assertEqual(f[key], ja[key])

    def test_guaranteed_match_at_same_sample(self):
        for body in ('a |-> a ##1 b', 'a ##[1:2] b |-> b', "a ##[1:2] b |-> 1'b1",
                     'if (a) a else nexttime b'):
            with self.subTest(body=body):
                self.assertEqual(ids(self.check(0, *OPTIONS, self.write(source(body)))), [])
        self.inspect('a |=> a ##1 b', 'requiredSequence', 1, 2)
        self.inspect('a |-> ##1 a ##1 b', 'requiredSequence', 1, 2)
        self.inspect("1'b1 ##1 b ##1 c", 'requiredSequence', 1, 2)
        self.inspect('a ##[1:2] b |=> b', 'boundedRange', 2, 3)

    def test_controls(self):
        # Fixed-end rewrites, unknown-length sequences and non-target guards.
        for body in ('a |-> b', 'a |=> c', 'a |-> ##2 b', 'a ##1 b |-> c',
                     'a ##1 !b ##1 b |-> c', 'a ##0 b', 'a ##[1:$] b |-> c',
                     "1'b1 ##1 b", "a |-> 1'b1 ##1 b", 'a |-> ##[1:2] b',
                     'a |-> b[*2]', 'if (a) b else c'):
            with self.subTest(body=body):
                self.assertEqual(ids(self.check(0, *OPTIONS, self.write(source(body)))), [])
        for kwargs in (dict(kind='assume'), dict(event='posedge clk iff c'),
                       dict(disable='!rst_n || c'), dict(disable="1'b0")):
            with self.subTest(kwargs=kwargs):
                path = self.write(source('a ##1 b', **kwargs))
                self.assertEqual(ids(self.check(0, *OPTIONS, path)), [])

    def test_explicit_compatibility_option(self):
        path = self.write(source('a ##[1:2] b |-> c'))
        standard = self.check(0, '--config', CONFIG, path)
        self.assertNotIn(RULE, standard['configuration']['optionalChecks'])
        self.assertEqual(ids(standard), ['KL-SVA-009'])
        extra = self.check(0, '--config', CONFIG, '--check', RULE, path)
        self.assertCountEqual(ids(extra), ['KL-SVA-009', RULE])
        self.check(2, '--profile', 'rtl', '--check', RULE, path)

    def test_mixed_role(self):
        paths = [self.write(source('a |-> b ##1 c', name=role), f'{role}/check.sv')
                 for role in ('rtl', 'tb', 'shared')]
        result = self.check(0, '--profile', 'mixed', '--rtl-dir', 'rtl', '--tb-dir', 'tb',
                            '--shared-dir', 'shared', '--check', RULE, *paths)
        self.assertEqual(ids(result), [RULE])
        f, = result['findings']
        self.assertEqual(f['role'], 'tb')
        self.assertEqual(f['location']['path'], 'tb/check.sv')


if __name__ == '__main__':
    unittest.main()
