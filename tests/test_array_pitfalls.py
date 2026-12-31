# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CliTestCase, ids
from test_editor import span

TRAVERSAL, REDUCTION = 'KL-TB-011', 'KL-TB-012'
TABLE = '''module m;
  int entries[int];
  bit [7:0] key;
  initial begin
    entries[1000] = 42;
    BODY
  end
endmodule
'''
ARRAY = '''module m;
  bit [7:0] data[4];
  bit [31:0] result;
  initial result = EXPR;
endmodule
'''


class ArrayPitfallsTest(CliTestCase):
    def test_traversal_conditions(self):
        for method, statement in (
            ('first', 'if (entries.first(key)) $display(key);'),
            ('last', 'if (!entries.last(key)) $error;'),
            ('next', 'while (entries.next(key)) $display(key);'),
            ('prev', 'do $display(key); while (entries.prev(key));'),
            ('next', 'for (; entries.next(key); ) $display(key);'),
        ):
            with self.subTest(statement=statement):
                src = TABLE.replace('BODY', statement)
                path = self.write(src)
                # The analyzer also warns about an omitted for-loop step.
                existing = ['slang/loop-cond-not-modified'] if statement.startswith('for') else []
                code = int(bool(existing))
                self.assertEqual(ids(self.check(code, '--profile', 'tb', path)), existing)
                result = self.check(code, '--profile', 'tb', '--check', TRAVERSAL, path)
                self.assertCountEqual(ids(result), [*existing, TRAVERSAL])
                f, = [item for item in result['findings'] if item['ruleId'] == TRAVERSAL]
                self.assertEqual(f['ruleId'], TRAVERSAL)
                self.assertEqual(f['severity'], 'advice')
                self.assertEqual(f['evidence'], dict(method=method, indexWidth=32,
                                                     argumentWidth=8, truncatedStatus=-1))
                self.assertEqual(span(src.encode(), f['location']), 'key')
                self.assertEqual([span(src.encode(), r) for r in f['relatedLocations']],
                                 ['entries', 'key'])

    def test_traversal_controls(self):
        for src in [
            TABLE.replace('BODY', 'if (entries.first(key) == 1) $display(key);'),
            TABLE.replace('BODY', 'status = entries.first(key);')
                 .replace('bit [7:0] key;', 'bit [7:0] key; int status;'),
            TABLE.replace('BODY', 'if (entries.first(key)) $display(key);')
                 .replace('bit [7:0]', 'int'),
            TABLE.replace('BODY', 'if (entries.first(key)) $display(key);')
                 .replace('bit [7:0]', 'string').replace('entries[int]', 'entries[string]')
                 .replace('entries[1000]', 'entries["a"]'),
            'module m; class c; function bit first(int k); return k[0]; endfunction endclass '
            'c t = new; initial if (t.first(0)) $error; endmodule',
        ]:
            self.assertNotIn(TRAVERSAL, ids(self.check(0, '--profile', 'tb', '--check',
                                                      TRAVERSAL, self.write(src))))

    def test_bound_width_and_existing_warning(self):
        for term, width, needed in [('', 8, 10), ('item', 8, 10), ('item[3:0]', 4, 6),
                                    ("item == 8'hff", 1, 3), ("9'(item)", 9, 10)]:
            with self.subTest(term=term):
                expr = 'data.sum()' + (f' with ({term})' if term else '')
                path = self.write(ARRAY.replace('EXPR', expr))
                self.assertEqual(ids(self.check(1, '--profile', 'tb', path)),
                                 ['slang/width-expand'])
                f, = self.check(1, '--profile', 'tb', '--check', REDUCTION, path)['findings']
                self.assertEqual(f['ruleId'], REDUCTION)
                self.assertEqual(f['severity'], 'warning')
                self.assertEqual(f['evidence']['fromWidth'], width)
                self.assertEqual(f['evidence']['toWidth'], 32)
                self.assertEqual(f['evidence']['requiredWidth'], needed)
                self.assertEqual(f['evidence']['withClause'], bool(term))
                self.assertEqual(f['originalDiagnostics'][0]['id'], 'width-expand')

    def test_controls(self):
        src = ARRAY.replace('EXPR', 'data.sum()')
        for control, code in [
            (src.replace('data[4]', 'data[1]'), 1),
            (src.replace('data[4]', 'data[]'), 1),
            (src.replace('data.sum()', "data.sum() with (10'(item))"), 1),
            (src.replace('data.sum()', "data.sum() with (int'(item))")
                .replace('bit [31:0]', 'int'), 0),
            (src.replace('data.sum()', 'data.xor()'), 1),
            (src.replace('bit [31:0]', 'bit [7:0]'), 0),
        ]:
            with self.subTest(control=control):
                self.assertNotIn(REDUCTION, ids(self.check(code, '--profile', 'tb', '--check',
                                                         REDUCTION, self.write(control))))

    def test_constraints_and_initializers(self):
        src = """module m;
  class c;
    rand bit a[3];
    constraint limit { a.sum() == 1'b1; }
  endclass
  bit [31:0] b[3];
  bit [63:0] total = b.sum();
  c req = new;
  initial if (!req.randomize() with { 1'b0 == a.sum(); }) $error;
endmodule
"""
        args = ('--profile', 'tb', '--check', REDUCTION, self.write(src))
        findings = self.check(1, *args)['findings']
        selected = [f['evidence'] for f in findings if f['ruleId'] == REDUCTION]
        self.assertCountEqual([(e['constraint'], e['requiredWidth']) for e in selected],
                              [(True, 2), (True, 2), (False, 34)])

    def test_signed_reinterpretation(self):
        src = ARRAY.replace('EXPR', "data.sum() with (byte'(item))").replace('bit [31:0]', 'int')
        report = self.check(1, '--profile', 'tb', '--check', REDUCTION, self.write(src))
        finding, = [f for f in report['findings'] if f['ruleId'] == REDUCTION]
        self.assertEqual(finding['evidence']['requiredWidth'], 10)

    def test_expansion_in_other_specialization(self):
        src = """module m #(parameter N=2);
  bit [7:0] data[N];
  bit [31:0] total;
  initial total = data.sum();
endmodule
module top; m #(1) u1(); m #(2) u2(); endmodule
"""
        report = self.check(1, '--profile', 'tb', '--check', REDUCTION, self.write(src))
        self.assertCountEqual([(f['ruleId'], f['instances'], f['severity'])
                               for f in report['findings']],
                              [('slang/width-expand', ['top.u1'], 'warning'),
                               (REDUCTION, ['top.u2'], 'advice')])

    def test_mixed_does_not_consume_unrelated_expansion(self):
        src = ARRAY.replace('EXPR', 'data.sum()')
        rtl = self.write(src, 'rtl/r.sv')
        tb = self.write(src.replace('module m', 'module t'), 'tb/t.sv')
        report = self.check(1, '--profile', 'mixed', '--rtl-dir', 'rtl', '--tb-dir', 'tb',
                            '--check', REDUCTION, rtl, tb)
        self.assertCountEqual([(f['role'], f['ruleId']) for f in report['findings']],
                              [('rtl', 'slang/width-expand'), ('tb', REDUCTION)])


if __name__ == '__main__':
    unittest.main()
