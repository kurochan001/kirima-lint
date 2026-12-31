# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest
from harness import CliTestCase, ids


ONEHOT = 'KL-SVA-003'
POSTPONED = 'KL-SVA-004'
PROCESS = 'KL-TB-010'


class AssertionPitfallsTest(CliTestCase):
    def inspect(self, src, check, count=1):
        path = self.write(src)
        self.assertTrue(self.check(0, '--profile', 'tb', path)['clean'])
        status = int(count > 0 and check != ONEHOT)
        options = ('--profile', 'tb', '--check', check, path)
        result = self.check(status, *options)
        self.assertEqual(ids(result), [check] * count)
        findings = result['findings']
        if count:
            translated = self.check(status, '--lang', 'ja', *options)
            self.assertEqual(ids(translated), ids(result))
            for item, other in zip(findings, translated['findings']):
                self.assertEqual(item['severity'], 'warning' if status else 'advice')
                for key in ('location', 'severity', 'evidence', 'fingerprint'):
                    self.assertEqual(item[key], other[key])
                self.assertNotEqual(item['message'], other['message'])
        return findings

    def test_onehot(self):
        for op in ('$onehot', '$onehot0'):
            for prefix, form in (('initial assert (', 'immediate'),
                                 ('assert property (@(posedge clk) ', 'concurrent')):
                with self.subTest(op=op, form=form):
                    def source(cond):
                        return f'''module m(input logic clk, input logic [3:0] grant, other);
  {prefix}{cond});
endmodule'''
                    cond = f'{op}(grant)'
                    src = source(cond)
                    f, = self.inspect(src, ONEHOT)
                    self.assertIn('!$isunknown(grant)', f['message'])
                    self.assertEqual(f['location']['column'], src.splitlines()[1].index(op) + 1)
                    self.assertEqual(f['relatedLocations'][0]['line'], 1)
                    example = "4'b01x0" if op == '$onehot' else "4'b00x0"
                    self.assertIn(example, f['message'])
                    self.assertEqual(f['evidence'], dict(function=op, signal='grant', width=4,
                                                         fourState=True, assertion=form,
                                                         example=dict(value=example, result=True)))
                    self.inspect(source(f'!$isunknown(grant) && {cond}'), ONEHOT, 0)
                    self.inspect(source(f'{cond} && !$isunknown(grant)'), ONEHOT, 0)
                    self.inspect(source(f'{cond} && !$isunknown(grant[3:0])'), ONEHOT, 0)
                    self.inspect(source(f'!$isunknown(other) && {cond}'), ONEHOT)
                    self.inspect(source(f'!$isunknown(grant[1:0]) && {cond}'), ONEHOT)
                    self.inspect(src.replace('logic [3:0]', 'bit [3:0]'), ONEHOT, 0)

    def test_onehot_boundaries(self):
        self.inspect('''module m(input logic clk, input logic [3:0] grant);
  initial begin
    $display("%b", $onehot0(grant));
    assert ($onehot(clk));
    assert ($onehot(grant[2:0]));
  end
  assert property (@(posedge clk) grant[0] |=> $onehot(grant));
  cover property (@(posedge clk) $onehot(grant));
endmodule''', ONEHOT, 0)

        for width, op, expected in ((1, '$onehot0', "1'bx"), (2, '$onehot', "2'b1x"),
                                    (33, '$onehot', None)):
            f, = self.inspect(f'''module m(input logic [{width-1}:0] grant);
  initial assert ({op}(grant));
endmodule''', ONEHOT)
            self.assertEqual(f['evidence'].get('example', {}).get('value'), expected)

    def test_postponed_writes(self):
        src = '''module m(input logic a);
  int n[string];
  function automatic void record(string key);
    n[key]++;
  endfunction
  always @(a) assert final (a) record("yes"); else record("no");
endmodule'''
        yes, no = self.inspect(src, POSTPONED, 2)
        for f, action in ((yes, 'pass'), (no, 'fail')):
            self.assertEqual(f['location']['line'], 6)
            self.assertEqual(f['evidence'], dict(action=action, region='Postponed',
                                                 subroutine='record', variable='n'))
            self.assertIn(4, [r['line'] for r in f['relatedLocations']])
        self.inspect(src.replace('assert final', 'assert #0'), POSTPONED, 0)
        self.inspect(src.replace('n[key]++;', '$display("%s", key);'), POSTPONED, 0)

    def test_postponed_task_boundaries(self):
        def source(body):
            return f'''module m(input logic valid);
  int hits;
  task automatic nested(); hits++; endtask
  task automatic record();
    {body}
  endtask
  always @(valid) assert final (valid) else record();
endmodule'''
        for body in ('hits = 1;', 'hits += 1;', '--hits;', 'int i; i = 2; hits = i;'):
            with self.subTest(body=body):
                self.inspect(source(body), POSTPONED)
        for body in ('int i; i = 1;', 'if (valid) hits++;', 'nested();',
                     'if (!valid) return; hits++;'):
            with self.subTest(body=body):
                self.inspect(source(body), POSTPONED, 0)

    def test_static_process_init(self):
        src = '''module m;
  initial begin
    static std::process here = std::process::self();
    $display("%b", here == null);
  end
endmodule'''
        f, = self.inspect(src, PROCESS)
        self.assertEqual(f['location']['column'], src.splitlines()[2].index('std::process::') + 1)
        self.assertEqual(f['evidence']['variable'], 'here')
        self.assertEqual(f['relatedLocations'][0]['line'], 3)
        self.inspect(src.replace('static ', 'automatic '), PROCESS, 0)
        self.inspect(src.replace('here =', 'here; here =', 1), PROCESS, 0)
        self.inspect(src.replace('std::', ''), PROCESS)
        self.inspect('module m; std::process here = std::process::self(); endmodule', PROCESS)
        self.inspect('module m; typedef std::process P; P here = P::self(); endmodule', PROCESS)
        field = 'module m; class C; static std::process p = std::process::self(); endclass endmodule'
        self.inspect(field, PROCESS)
        self.inspect(field.replace('static ', ''), PROCESS, 0)
        self.inspect('''package custom;
  class process;
    static function process self(); return null; endfunction
  endclass
endpackage
module m; custom::process here = custom::process::self(); endmodule''', PROCESS, 0)


if __name__ == '__main__':
    unittest.main()
