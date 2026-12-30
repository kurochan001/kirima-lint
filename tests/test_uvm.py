# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Small independent method declarations exercise binding without a UVM download."""
import unittest
from harness import CliTestCase, ids

PREFIX = '''package uvm_pkg;
  class uvm_config_db #(type T = bit);
    static function bit get(int context_id, string path, string key, inout T result);
      return 0;
    endfunction
  endclass
  class uvm_object;
    function bit compare(uvm_object other, int options=0);
      return 1;
    endfunction
  endclass
endpackage
module test;
  import uvm_pkg::*;
  int val;
  uvm_object a,b;
  function void check_result(bit success);
    if (!success) $fatal(1);
  endfunction
  initial begin
'''
SUFFIX = '\n  end\nendmodule\n'
GET = 'uvm_config_db#(int)::get(1, "", "option", val)'
COMPARE = 'a.compare(b)'
OPTIONS = ('--profile', 'tb', '--check', 'KL-UVM-001', '--check', 'KL-UVM-002')


class UvmTest(CliTestCase):
    def test_call_range(self):
        from test_editor import span
        for call in (GET, COMPARE):
            with self.subTest(call=call):
                src = PREFIX + f"    void'({call});" + SUFFIX
                f, = self.check(0, *OPTIONS, self.write(src))['findings']
                self.assertEqual(span(src.encode(), f['location']), call)

    def test_unused_and_explicit(self):
        for rule, call in [('KL-UVM-001', GET), ('KL-UVM-002', COMPARE)]:
            with self.subTest(rule=rule):
                body = f"    {call};\n    void'({call});"
                path = self.write(PREFIX + body + SUFFIX)
                self.assertEqual(ids(self.check(1, '--profile', 'tb', path)), ['slang/unused-result'])
                r = self.check(1, *OPTIONS, path)
                self.assertEqual(ids(r), [rule, rule])
                bare, discard = r['findings']
                self.assertEqual(bare['severity'], 'warning')
                self.assertEqual(bare['originalDiagnostics'][0]['id'], 'unused-result')
                self.assertEqual(bare['evidence']['use'], 'unused')
                self.assertEqual(discard['severity'], 'advice')
                self.assertEqual(discard['evidence']['use'], 'void-cast')
                self.assertEqual(discard['evidence']['package'], 'uvm_pkg')
                self.assertTrue(discard['relatedLocations'])
                self.assertNotIn('originalDiagnostics', discard)
                self.check(0, *OPTIONS, self.write(PREFIX + f"void'({call});" + SUFFIX))

    def test_results_checked(self):
        for call in [GET, COMPARE]:
            body = f'if (!{call}) $fatal(1); check_result({call});'
            self.assertTrue(self.check(0, *OPTIONS, self.write(PREFIX + body + SUFFIX))['clean'])

    def test_other_package_and_signature(self):
        body = f"void'({GET}); void'({COMPARE});"
        for s in [PREFIX.replace('uvm_pkg', 'other_pkg'),
                  PREFIX.replace('inout T', 'input T').replace('int options=0', 'int options=0, int mask=0')]:
            self.assertTrue(self.check(0, *OPTIONS, self.write(s + body + SUFFIX))['clean'])
        s = (PREFIX + f'{COMPARE};' + SUFFIX).replace('uvm_pkg', 'other_pkg')
        self.assertEqual(ids(self.check(1, *OPTIONS, self.write(s))), ['slang/unused-result'])

    def test_inherited_compare(self):
        s = PREFIX.replace('  uvm_object a,b;', '''  class transaction extends uvm_object;
  endclass
  transaction a,b;''')
        self.assertEqual(ids(self.check(0, *OPTIONS, self.write(s + f"void'({COMPARE});" + SUFFIX))),
                         ['KL-UVM-002'])


if __name__ == '__main__':
    unittest.main()
