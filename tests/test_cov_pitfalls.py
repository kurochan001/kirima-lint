# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CliTestCase, ids


TRANSITION = 'KL-COV-002'
MEASUREMENT = 'KL-COV-003'
ARGS = ('--profile', 'tb', '--check', TRANSITION, '--check', MEASUREMENT)

BINS = '''module m;
  bit [2:0] state;
  covergroup flow;
    cp: coverpoint state {
      bins hops[] = (1 => 2, 3 => 4);
      bins pairs = (0, 1 => 4, 5);
    }
  endgroup
  flow cg = new;
  initial begin
    state = 2;
    cg.sample();
  end
endmodule
'''

MEASURE = '''module leaf(input bit d);
  bit copy;
  always @(d) copy = d;
endmodule
module m;
  bit d;
  leaf target(d);
  int first, last, saved;
  initial begin
    #1 d = 1;
    #1;
    first = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
    saved = $coverage_save(`SV_COV_TOGGLE, "probe_db");
    last = $coverage_get(`SV_COV_TOGGLE, `SV_COV_HIER, m);
    $display("unchanged %b, status %0d", first == last, saved);
  end
endmodule
'''


class CoveragePitfallsTest(CliTestCase):
    def advice(self, source, rule):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        self.check(2, '--profile', 'rtl', '--check', rule, path)
        findings = []
        for lang in ('en', 'ja'):
            report = self.check(0, '--profile', 'tb', '--check', rule, '--lang', lang, path)
            self.assertEqual(ids(report), [rule])
            finding, = report['findings']
            self.assertEqual(finding['severity'], 'advice')
            self.assertNotIn('remedies', finding)
            findings.append(finding)
        en, ja = findings
        self.assertNotEqual(en['message'], ja['message'])
        for key in ('evidence', 'location'):
            self.assertEqual(en[key], ja[key])
        return en

    def test_path_and_comma(self):
        f = self.advice(BINS, TRANSITION)
        self.assertEqual(f['evidence'], dict(bin='hops', sampleCount=3,
                                            steps=[['1'], ['2', '3'], ['4']]))
        self.assertIn('1 → 2 → 4', f['message'])
        self.assertIn('1 → 3 → 4', f['message'])
        loc = f['location']
        col = BINS.splitlines()[4].index(',') + 1
        self.assertEqual((loc['line'], loc['column'], loc['endColumn']), (5, col, col + 1))
        self.assertEqual([x['line'] for x in f['relatedLocations']], [5])

    def test_grouped_choices_and_instances(self):
        src = BINS.replace('1 => 2, 3 => 4', "0 => 3'd1, 2, 3 => 4, 5 => 6")
        src += 'module tb; m a(); m b(); endmodule\n'
        f, = self.check(0, *ARGS, self.write(src))['findings']
        self.assertEqual(f['evidence']['steps'], [['0'], ["3'd1", '2', '3'], ['4', '5'], ['6']])
        self.assertEqual(f['evidence']['sampleCount'], 4)
        self.assertEqual(set(f['instances']), {'tb.a', 'tb.b'})

    def test_other_transition_forms(self):
        for form in ('(1 => 2), (3 => 4)', '(1 => 2 => 3)', '(1, 2 => 3 => 4, 5)',
                     '(1 => 2, 3 [* 2] => 4)', '(1 => [2:3], 4 => 5)'):
            with self.subTest(form=form):
                src = BINS.replace('(1 => 2, 3 => 4)', form)
                self.assertEqual(ids(self.check(0, *ARGS, self.write(src))), [])

    def test_measurement_locations(self):
        f = self.advice(MEASURE, MEASUREMENT)
        self.assertEqual(f['evidence'], dict(target='m', before='first', saved='saved', after='last'))
        self.assertEqual(f['location']['line'], 12)
        self.assertEqual([x['line'] for x in f['relatedLocations']], [13, 14, 15])

    def test_measurement_uses(self):
        display = MEASURE.splitlines()[14]
        for use in ('if (last != first) $error;', 'assert (first == last);',
                    'saved = $coverage_merge(`SV_COV_TOGGLE, "db"); check(last == first);'):
            with self.subTest(use=use):
                src = MEASURE.replace(display, use).replace('module m;', '''module m;
  task automatic check(input bit ok); if (!ok) $error; endtask''')
                self.assertEqual(ids(self.check(0, *ARGS, self.write(src))), [MEASUREMENT])

    def test_resolved_ancestor_and_different_targets(self):
        src = MEASURE.replace(', m);', ', $root.tb);') + 'module tb; m inst(); endmodule\n'
        f, = self.check(0, *ARGS, self.write(src))['findings']
        self.assertEqual(f['evidence']['target'], 'tb')
        src = MEASURE.replace(', m);', ', target);', 1)
        self.assertEqual(ids(self.check(0, *ARGS, self.write(src))), [])

    def test_reused_body_reports_the_actual_target(self):
        src = MEASURE + 'module top; m u0(); m u1(); endmodule\n'
        findings = self.check(0, *ARGS, self.write(src))['findings']
        self.assertCountEqual([(f['evidence']['target'], f['instances']) for f in findings],
                              [('top.u0', ['top.u0']), ('top.u1', ['top.u1'])])

    def test_output_overwrites_measurement(self):
        src = MEASURE.replace('module m;', '''module m;
  task automatic fresh(output int result); result = 2; endtask''')
        src = src.replace('$display', 'fresh(last); $display')
        self.assertEqual(ids(self.check(0, *ARGS, self.write(src))), [])

    def test_intervening_side_effects(self):
        src = MEASURE.replace('initial begin', 'task automatic update(); first = 0; endtask\n  initial begin')
        for stmt in ('update();', '$display(last++);', '$display((first = 1));'):
            with self.subTest(stmt=stmt):
                data = src.replace('$display', stmt + ' $display')
                self.assertEqual(ids(self.check(0, *ARGS, self.write(data))), [])

    def test_measurement_controls(self):
        for old, new in [
            (', m);', ', target);'),
            (', m);', ', "m");'),
            ('last = $coverage_get', 'last = $coverage_get_max'),
            ('`SV_COV_HIER', '`SV_COV_MODULE'),
            ('`SV_COV_TOGGLE', '`SV_COV_STATEMENT'),
            ('first == last', 'first == saved'),
            ('$display', 'first = 0; $display'),
            ('saved = $coverage_save', '#1; saved = $coverage_save'),
            ('int first, last, saved;\n  initial begin', 'initial begin\n    int first, last, saved;'),
        ]:
            with self.subTest(old=old, new=new):
                self.assertIn(old, MEASURE)
                self.assertEqual(ids(self.check(0, *ARGS, self.write(MEASURE.replace(old, new)))), [])


if __name__ == '__main__':
    unittest.main()
