# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""A bounded run_phase path with independently written method declarations."""
import unittest

from harness import CASES, CliTestCase
from test_editor import span


RULE = 'KL-UVM-003'
OPTIONS = ('--profile', 'tb', '--check', RULE)
EXAMPLE = (CASES / 'objection.sv').read_text()


class ObjectionTest(CliTestCase):
    def test_early_return(self):
        path = self.write(EXAMPLE)
        self.assertTrue(self.check(0, '--profile', 'tb', path)['clean'])
        self.check(2, '--check', RULE, path)
        for language in ('en', 'ja'):
            r = self.check(0, *OPTIONS, '--lang', language, path)
            f, = r['findings']
            self.assertEqual(f['ruleId'], RULE)
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(EXAMPLE.encode(), f['location']), 'return')
            self.assertEqual([loc['line'] for loc in f['relatedLocations']], [20, 21, 22])
            self.assertEqual(f['evidence'], {'package': 'uvm_pkg', 'class': 'driver',
                                             'task': 'run_phase', 'phase': 'phase',
                                             'object': 'this', 'condition': 'stop_now'})
            self.assertIn('飛ばし' if language == 'ja' else 'bypasses', f['message'])

    def test_phase_identity(self):
        for src in (EXAMPLE.replace('if (stop_now)', 'if (this.stop_now)'),
                    EXAMPLE.replace('return;', 'begin return; end'),
                    EXAMPLE.replace('phase phase', 'phase p').replace('phase.', 'p.')):
            f, = self.check(0, *OPTIONS, self.write(src))['findings']
            self.assertEqual(f['ruleId'], RULE)
            self.assertEqual(span(src.encode(), f['location']), 'return')

    def test_balanced_or_unproven_paths(self):
        pair = 'phase.drop_objection(this); return;'
        for before, after in [
                ('return;', 'begin ' + pair + ' end'),
                ('return;', 'return; else #1;'),
                ('return;', '$display("continue");'),
                ('phase.raise_objection(this);', ''),
                ('phase.drop_objection(this);', ''),
                ('phase.raise_objection(this);', 'if (!stop_now) phase.raise_objection(this);'),
                ('phase.drop_objection(this);', 'phase.drop_objection(this, "", 2);'),
                ('phase.raise_objection(this);', 'phase.raise_objection(this, "start");'),
                ('bit stop_now;', 'static bit stop_now;'),
                ('bit stop_now;', 'const bit stop_now=0;'),
                ('(stop_now)', "(1'b0)"),
                ('uvm_pkg', 'other_pkg'),
                ('count=1', 'count=0'),
                ('driver extends uvm_component', 'driver extends uvm_object'),
                ('run_phase', 'other_phase')]:
            with self.subTest(before=before, after=after):
                r = self.check(0, *OPTIONS, self.write(EXAMPLE.replace(before, after)))
                self.assertTrue(r['clean'], r['findings'])

    def test_different_references(self):
        for decl, before, after in [
                ('uvm_phase other;', 'phase.drop', 'other.drop'),
                ('uvm_object other;', 'drop_objection(this)', 'drop_objection(other)'),
                ('driver other;', 'if (stop_now)', 'if (other.stop_now)'),
                ('', 'return;', '`EARLY')]:
            with self.subTest(after=after):
                src = EXAMPLE.replace('bit stop_now;', 'bit stop_now; ' + decl)
                src = '`define EARLY return;\n' + src.replace(before, after)
                self.assertTrue(self.check(0, *OPTIONS, self.write(src))['clean'])


if __name__ == '__main__':
    unittest.main()
