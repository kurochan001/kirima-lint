# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Apply only to a private test copy and rerun with the same flags."""
import unittest

from harness import CliTestCase
from test_editor import SAMPLES, span


class RemedyTest(CliTestCase):
    def test_choices(self):
        template = (SAMPLES / 'tb/check.sv').read_text()
        for expression in ['got != exp', 'got!=exp', 'got\t!= exp']:
            for lang in ['en', 'ja']:
                source = template.replace('got != exp', expression)
                path = self.write(source)
                args = ('--profile', 'tb', '--lang', lang, path)
                original = self.check(1, *args)
                self.assertEqual((self.work / path).read_text(), source)
                f, = original['findings']
                self.assertEqual(span(source.encode(), f['location']), expression)
                reject, match = f['remedies']
                self.assertEqual(reject['id'], 'reject-unknown')
                self.assertEqual(match['id'], 'match-unknown')
                self.assertEqual(reject['replacement'], '$isunknown({got, exp}) || (got !== exp)')
                self.assertEqual(match['replacement'], 'got !== exp')
                for option in (reject, match):
                    self.assertEqual(option['original'], expression)
                    self.assertTrue(option['intent'] and option['sideEffect'])
                    self.write(source.replace(expression, option['replacement']))
                    after = self.check(0, *args)
                    self.assertTrue(after['clean'])
                    self.assertEqual(original['configSha256'], after['configSha256'])
                    self.assertNotEqual(original['inputs'], after['inputs'])

    def test_no_unsafe_edits(self):
        for expression in ['a /* keep */ != b', 'a !=\n b', 'a != `B', 'a `NE b',
                           'f(a) != b', 'a[0] != b[0]', 'a != 4\'b000x', 'a != wide']:
            with self.subTest(expression=expression):
                src = ('`define NE !=\n`define B b\nmodule m(input logic [3:0] a,b, '
                       'input logic [7:0] wide); function logic [3:0] f(input logic [3:0] x); '
                       'return x; endfunction initial if (' + expression + ') $error; endmodule')
                findings = self.check(1, '--profile', 'tb', self.write(src))['findings']
                cmp, = [f for f in findings if f['ruleId'] == 'KL-TB-001']
                self.assertNotIn('remedies', cmp)

    def test_external_and_known(self):
        src = self.write((SAMPLES / 'tb/check.sv').read_text(), 'other/source.sv')
        args = ('--profile', 'tb', src)
        base = self.write(self.invoke(*args, '--format', 'baseline').stdout, 'known.json')
        for r in (self.check(0, *args, '--baseline', base),
                  self.check(1, *args, '--external-dir', 'other')):
            f, = r['findings']
            self.assertNotIn('remedies', f)


if __name__ == '__main__':
    unittest.main()
