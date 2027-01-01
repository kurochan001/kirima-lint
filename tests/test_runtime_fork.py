# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check how far disable fork reaches beyond a join_any race."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-TB-027'
WATCH = 'fork watch(); join_none'
RACE = 'fork wait (done); #100; join_any'


class RuntimeForkTest(CliTestCase):
    def inspect(self, body, count=0):
        source = f"""module demo;
  bit done, skip;
  task automatic watch; #500 $display("still watching"); endtask
  initial begin
    {body}
    #1 $display("next step");
  end
endmodule
"""
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', RULE, path)
        self.assertEqual(ids(result), [RULE] * count)
        for f in result['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(source.encode(), f['location']), 'disable fork;')
            self.assertEqual(f['evidence'], dict(background='join_none', race='join_any'))
            lines = source.splitlines()
            for r in f['relatedLocations']:
                self.assertTrue(lines[r['line'] - 1][r['column'] - 1:].startswith('fork'))
        return result['findings']

    def test_background_process_is_ended(self):
        f, = self.inspect(f'{WATCH}\n{RACE}\ndisable fork;', 1)
        self.assertEqual([r['line'] for r in f['relatedLocations']], [5, 6])
        for body in (f'{WATCH} {RACE} if (!done) $display("timeout"); disable fork;',
                     f'{WATCH} repeat (2) begin {RACE} disable fork; end',
                     f'{WATCH} if (skip) begin {RACE} disable fork; end',
                     f'begin : start {WATCH} end {RACE} disable fork;',
                     f'fork begin {WATCH} {RACE} disable fork; #1; end join'):
            with self.subTest(body=body):
                self.inspect(body, 1)

    def test_scoped_or_intended(self):
        for body in (f'{WATCH} fork begin {RACE} disable fork; end join',
                     f'{RACE} disable fork;',
                     f'{WATCH} #10; disable fork;',
                     f'{WATCH} wait fork; {RACE} disable fork;',
                     f'{WATCH} disable fork; {RACE} disable fork;',
                     f'{RACE} {WATCH} disable fork;',
                     f'{WATCH} {RACE} disable fork; $finish;',
                     f'fork begin {WATCH} #1; end join {RACE} disable fork;',
                     f'if (skip) begin {WATCH} end {RACE} disable fork;',
                     f'{WATCH} {RACE}'):
            with self.subTest(body=body):
                self.inspect(body)

    def test_class_task(self):
        source = f"""module demo;
  class env;
    bit done;
    task watch; #500 $display("still watching"); endtask
    task run; {WATCH} {RACE} disable fork; #1 $display("next"); endtask
  endclass
  env e = new;
  initial e.run();
endmodule
"""
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', '--check', RULE, path)), [RULE])


if __name__ == '__main__':
    unittest.main()
