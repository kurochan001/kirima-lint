# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CliTestCase, ids


RULE = 'KL-TB-013'


class BooleanGuardTest(CliTestCase):
    def test_operator_and_merge(self):
        # In a [4:7] declaration the least significant bit has index 7.
        cases = (
            ('if (flags & !$onehot(flags)) $display("hit");', '!', 'right'),
            ('while ((!ok) & flags) break;', '!', 'left'),
            ('do $display("hit"); while (flags & $onehot0(flags));', '$onehot0', 'right'),
            ("for (; (flags == 4'd2) & flags;) break;", '==', 'left'),
            ("if ((flags > 4'd2) & flags) $display(1);", '>', 'left'),
            ('if (flags & $isunknown(flags)) $display(1);', '$isunknown', 'right'),
            ('if (flags & $onehot(flags)) $display(1);', '$onehot', 'right'),
        )
        for statement, predicate, side in cases:
            with self.subTest(statement=statement):
                src = f'''module m(input bit [4:7] flags, input bit ok);
  initial {statement}
endmodule'''
                path = self.write(src)
                before = self.check(1, '--profile', 'tb', path)
                self.assertEqual(ids(before), ['slang/bitwise-op-mismatch'])
                args = ('--profile', 'tb', '--check', RULE, path)
                after = self.check(1, *args)
                self.assertEqual(ids(after), [RULE])
                finding, = after['findings']
                self.assertEqual(finding['severity'], 'warning')
                self.assertEqual(finding['location'], before['findings'][0]['location'])
                self.assertEqual(finding['location']['column'], src.splitlines()[1].index('&') + 1)
                original, = finding['originalDiagnostics']
                self.assertEqual(original['id'], 'bitwise-op-mismatch')
                self.assertEqual(original['message'], before['findings'][0]['message'])
                self.assertEqual(finding['evidence'], dict(signal='flags', width=4, lsbIndex=7,
                                                           predicate=predicate, predicateSide=side))
                self.assertIn('flags[7]', finding['message'])
                self.assertIn('&&', finding['message'])
                self.assertEqual([loc['line'] for loc in finding['relatedLocations']], [1, 2])
                other, = self.check(1, '--lang', 'ja', *args)['findings']
                self.assertNotEqual(other['message'], finding['message'])
                for key in ('location', 'evidence', 'severity', 'fingerprint'):
                    self.assertEqual(finding[key], other[key])

    def test_local_typedef(self):
        path = self.write('''module m;
  typedef bit [31:0] flag_t;
  function automatic bit invalid(flag_t operations);
    flag_t flags;
    flags = operations;
    if (flags & !$onehot(flags)) return 1;
    return 0;
  endfunction
endmodule''')
        finding, = self.check(1, '--profile', 'tb', '--check', RULE, path)['findings']
        self.assertEqual(finding['ruleId'], RULE)
        self.assertEqual(finding['evidence']['lsbIndex'], 0)
        self.assertEqual(finding['evidence']['width'], 32)

    def test_controls_preserve_original_diagnostics(self):
        for expression, code in (
            ("(flags != '0) && !$onehot(flags)", 0),
            ('flags[0] & !ok', 0), ('ok & !ok', 0), ("flags & 4'b0011", 0),
            ("flags & 4'(!ok)", 0), ('flags & ok', 1), ('flags & predicate()', 1),
            ('signed_flags & !ok', 1), ("(flags & !ok) != '0", 1),
            ('flags && !$onehot(flags)', 1), ('flags & (ok && !ok)', 1),
        ):
            with self.subTest(expression=expression):
                path = self.write(f'''module m(input logic [3:0] flags, input logic ok,
         input logic signed [3:0] signed_flags);
  function automatic bit predicate(); return ok; endfunction
  initial if ({expression}) $display("hit");
endmodule''')
                before = self.check(code, '--profile', 'tb', path)
                after = self.check(code, '--profile', 'tb', '--check', RULE, path)
                self.assertEqual(ids(after), ids(before))


if __name__ == '__main__':
    unittest.main()
