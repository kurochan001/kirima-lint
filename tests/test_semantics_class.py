# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Construction order and hidden random variables."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

ORDER = 'KL-TB-039'
HIDDEN = 'KL-RAND-006'


class SemanticsClassTest(SemanticsCase):
    def order(self, derived, count=0, call='setup();', virtual='virtual '):
        return self.lint(f'''module m;
  class base;
    int level;
    function new(); {call} endfunction
    {virtual}function void setup(); endfunction
  endclass
  class child extends base;
    {derived}
  endclass
endmodule''', ORDER, count)

    def test_value_lost_after_super_new(self):
        for field, write, target, initialized in (
                ('int depth = 4;', 'depth = 16;', 'depth', True),
                ('int depth;', 'this.depth = 16;', 'this.depth', False),
                ('int depth[4];', 'depth[0] = 1;', 'depth[0]', False),
                ('int depth[$];', 'depth.push_back(1);', 'depth', False),
                ('base depth;', 'if (level == 0) depth = null;', 'depth', False)):
            with self.subTest(field=field):
                source, (item,) = self.order(
                    f'{field} virtual function void setup(); {write} endfunction', 1)
                self.assertEqual(item['evidence'], {
                    'property': 'depth', 'method': 'setup', 'base': 'base',
                    'initializer': initialized})
                self.assertEqual(span(source, item['location']), target)
                call, declared = self.related(source, item)
                self.assertTrue(call.startswith('setup();'))
                self.assertTrue(declared.startswith('depth'))

    def test_extern_method_and_indirect_base(self):
        self.lint('''module m;
  class base;
    extern function new();
    virtual function void setup(); endfunction
  endclass
  function base::new(); this.setup(); endfunction
  class middle extends base; endclass
  class child extends middle;
    int depth = 4;
    extern virtual function void setup();
  endclass
  function void child::setup(); depth = 16; endfunction
endmodule''', ORDER, 1)

    def test_values_that_remain(self):
        for derived in ('virtual function void setup(); level = 1; endfunction',
                        'static int depth; virtual function void setup(); depth = 1; endfunction',
                        'int depth = 4; virtual function void setup(); $display(depth); endfunction',
                        'int depth; function new(); super.new(); depth = 1; endfunction',
                        'int depth; virtual function void other(); depth = 1; endfunction'):
            with self.subTest(derived=derived):
                self.order(derived)
        write = 'int depth; {}function void setup(); depth = 1; endfunction'
        self.order(write.replace('{}', ''), virtual='')
        self.order(write.replace('{}', 'virtual '), call='')
        # super selects the version of the parent, so the override does not run.
        self.lint('''module m;
  class root; virtual function void setup(); endfunction endclass
  class base extends root; function new(); super.setup(); endfunction endclass
  class child extends base;
    int depth; virtual function void setup(); depth = 1; endfunction
  endclass
endmodule''', ORDER)

    def test_constructor_that_repeats_the_setup(self):
        method = 'int depth; virtual function void setup(); depth = 1; endfunction '
        for body in ('setup();', 'depth = 2;'):
            with self.subTest(body=body):
                self.order(f'{method} function new(); super.new(); {body} endfunction')
        self.order(f'{method} function new(); super.new(); level = 2; endfunction', 1)

    def hidden(self, derived, count=0, base='rand bit [7:0] len;',
               rule='constraint legal { len inside {[1:16]}; }'):
        return self.lint(f'''module m;
  class packet;
    {base}
    {rule}
  endclass
  class big extends packet;
    {derived}
  endclass
endmodule''', HIDDEN, count)

    def test_constraint_on_the_hidden_variable(self):
        for derived in ('rand bit [7:0] len;', 'randc bit [3:0] len;',
                        'rand int len; constraint more { len > 2; }'):
            with self.subTest(derived=derived):
                source, (item,) = self.hidden(derived, 1)
                self.assertEqual(item['evidence'],
                                 {'variable': 'len', 'base': 'packet', 'constraint': 'legal'})
                self.assertEqual(span(source, item['location']), 'len')
                declared, rule = self.related(source, item)
                self.assertTrue(declared.startswith('len;'))
                self.assertTrue(rule.startswith('legal'))

    def test_variables_that_stay_constrained(self):
        self.hidden('constraint more { len > 2; }')
        self.hidden('rand bit [7:0] size;')
        self.hidden('bit [7:0] len;')
        self.hidden('rand bit [7:0] len;', base='local rand bit [7:0] len;')
        self.hidden('rand bit [7:0] len;', rule='')
        self.hidden('rand bit [7:0] len;', base='rand bit [7:0] len, other;',
                    rule='constraint legal { other < 4; }')

    def test_replaced_or_linked_constraint(self):
        self.hidden('rand bit [7:0] len; constraint legal { len < 100; }')
        self.hidden('rand bit [7:0] len; constraint same { super.len == len; }')
        source = '''module m;
  class packet; rand int len; constraint legal { len < 4; } endclass
  class middle extends packet; constraint %s { len < 8; } endclass
  class big extends middle; rand int len; endclass
endmodule'''
        for name in ('legal', 'other'):
            with self.subTest(name=name):
                _, (item,) = self.lint(source % name, HIDDEN, 1)
                self.assertEqual(item['evidence']['constraint'], name)

    def test_constraint_in_a_class_between(self):
        self.lint('''module m;
  class packet; rand int len; endclass
  class bounded extends packet; constraint legal { len < 4; } endclass
  class big extends bounded; rand int len; endclass
endmodule''', HIDDEN, 1)


if __name__ == '__main__':
    unittest.main()
