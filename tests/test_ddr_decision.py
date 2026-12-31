# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Exercise literal-controlled testbench decisions, including four-state controls."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-TB-017'


class DdrDecisionTest(CliTestCase):
    def inspect(self, condition, expected=None, context='if'):
        statement = (f'initial if ({condition}) $error("mismatch");' if context == 'if'
                     else f'function automatic logic good(); return {condition}; endfunction')
        src = f"""module m #(parameter bit MODE = 0)(input logic a, b);
  {statement}
endmodule
"""
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', RULE, path)
        if expected is None:
            self.assertEqual(ids(report), [])
            return
        token, op, value = expected
        self.assertEqual(ids(report), [RULE])
        f, = report['findings']
        self.assertEqual(f['severity'], 'advice')
        self.assertEqual(span(src.encode(), f['location']), token)
        self.assertEqual(f['evidence'], dict(context=context, result=value, operator=op))
        self.assertEqual(len(f.get('relatedLocations', [])), int(op != 'literal'))

    def test_forced_decision(self):
        for context in ('if', 'return'):
            for condition, token, op, value in (("a && 1'b0", "1'b0", '&&', False),
                                                ("'1 || a", "'1", '||', True),
                                                ("a && (0 && b)", '0', '&&', False),
                                                ("a || 1'b1 || b", "1'b1", '||', True)):
                with self.subTest(context=context, condition=condition):
                    self.inspect(condition, (token, op, value), context)

    def test_disabled_if(self):
        for literal in ("1'b0", '0', "'0"):
            self.inspect(literal, (literal, 'literal', False))

    def test_constants_and_local_subexpressions(self):
        for context in ('if', 'return'):
            for cond in ("1'b1", 'a && MODE', 'a || 0', "a && 1'b1", 'a || b',
                         "a && 1'bx", "a || 'z", '(a && 0) || b', 'a && (b || 1)'):
                with self.subTest(context=context, condition=cond):
                    self.inspect(cond, context=context)
        self.inspect("1'b0", context='return')


if __name__ == '__main__':
    unittest.main()
