# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Expression names and glob portability in the UVM configuration database."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

FIELD, LITERAL, PLUS = 'KL-UVM-010', 'KL-UVM-011', 'KL-UVM-012'
RULES = (FIELD, LITERAL, PLUS)
LIBRARY = '''package uvm_pkg;
  class uvm_component; endclass
  class uvm_config_db #(type T = int);
    static function void set(uvm_component cntxt, string inst_name, string field_name, T value);
    endfunction
  endclass
  function automatic bit uvm_is_match(string expr, string str);
    return expr == str;
  endfunction
endpackage
module demo;
  import uvm_pkg::*;
  typedef uvm_config_db#(int) db;
'''


def design(call):
    return LIBRARY + '  initial ' + call + ';\nendmodule\n'


class KirimaPatternTest(CliTestCase):
    def inspect(self, src, *expected, checks=RULES):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        opts = [arg for rule in checks for arg in ('--check', rule)]
        report = self.check(0, '--profile', 'tb', *opts, path)
        self.assertCountEqual(ids(report), expected)
        out = {}
        for f in report['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 1)
            self.assertEqual(f['evidence']['package'], 'uvm_pkg')
            out[f['ruleId']] = (span(src.encode(), f['location']), f['evidence'])
        return out

    def test_field_patterns(self):
        for field in ('limit*', 'ch?', 'index+', '/^word[0-9]$/'):
            with self.subTest(field=field):
                src = design(f'db::set(null, "top.*", "{field}", 42)')
                site, evidence = self.inspect(src, FIELD)[FIELD]
                self.assertEqual(site, f'"{field}"')
                self.assertEqual(evidence['argument'], 'field_name')
                self.assertEqual(evidence['notation'], 'regex' if field[0] == '/' else 'glob')

    def test_special_characters(self):
        for pattern, marker in [('^agent', '^'), ('agent$', '$'), ('a|b', '|'),
                                ('a{2}', '{'), ('a}', '}'), (r'a\\b', '\\')]:
            with self.subTest(pattern=pattern):
                src = design(f'void\'(uvm_is_match("{pattern}", "a+b"))')
                site, evidence = self.inspect(src, LITERAL)[LITERAL]
                self.assertEqual(site, f'"{pattern}"')
                self.assertEqual(evidence['argument'], 'expr')
                self.assertEqual(evidence['marker'], marker)
        site, ev = self.inspect(design('void\'(uvm_is_match("a+b", "aXb"))'), PLUS)[PLUS]
        self.assertEqual(site, '"a+b"')
        self.assertEqual(ev['marker'], '+')

    def test_named_arguments_and_opt_in(self):
        src = design('db::set(.value(1), .field_name("f?"), .cntxt(null), .inst_name("^a+"))')
        findings = self.inspect(src, FIELD, LITERAL, PLUS)
        for rule in RULES:
            self.assertEqual(findings[rule][1]['argument'],
                             'field_name' if rule == FIELD else 'inst_name')
            self.inspect(src, rule, checks=(rule,))

    def test_constants_and_non_patterns(self):
        src = design('db::set(null, "env.?*", KEY, 42)').replace(
            '  initial ', '  localparam string KEY = "limit*";\n  initial ')
        self.assertEqual(self.inspect(src, FIELD)[FIELD][0], 'KEY')
        self.inspect(src.replace('localparam string', 'string'))
        self.inspect(design('db::set(null, "/^env[0-9]+$/", "exact", 1)'))
        self.inspect(design('void\'(uvm_is_match("/^a|b+$/", "a+"))'))
        self.inspect(design('void\'(uvm_is_match("a?*b", "a+b$"))'))

    def test_unrelated_symbols(self):
        src = design('db::set(null, "a+", "q*", 42)')
        self.inspect(src.replace('uvm_pkg', 'my_pkg'))
        self.inspect(src.replace('uvm_config_db', 'uvm_resource_db'))
        self.inspect(src.replace('uvm_component cntxt', 'int cntxt').replace('null', '0'))
        src = design('void\'(uvm_is_match("^a+", "a"))')
        self.inspect(src.replace('uvm_pkg', 'another'))
        self.inspect(src.replace('bit uvm_is_match', 'logic uvm_is_match'))


if __name__ == '__main__':
    unittest.main()
