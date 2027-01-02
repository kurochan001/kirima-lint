# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Bind sequence contracts against small, independently declared library types."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

LIBRARY = '''package uvm_pkg;
  class uvm_object; endclass
  class uvm_component extends uvm_object; endclass
  class uvm_object_wrapper extends uvm_object; endclass
  class uvm_object_registry #(type T=uvm_object) extends uvm_object_wrapper; endclass
  class uvm_config_db #(type T=int);
    static function void set(uvm_component parent, string path, string key, T value);
    endfunction
  endclass
  class uvm_sequence_item extends uvm_object;
    virtual function bit is_item(); return 1; endfunction
  endclass
  class uvm_sequencer_base extends uvm_component; endclass
  class uvm_sequence_base extends uvm_sequence_item;
    virtual task start_item(uvm_sequence_item item, int prio=-1, uvm_sequencer_base sqr=null);
    endtask
    virtual task finish_item(uvm_sequence_item item, int prio=-1); endtask
    virtual function bit is_item(); return 0; endfunction
  endclass
  class uvm_sequence #(type T=uvm_sequence_item) extends uvm_sequence_base; endclass
endpackage
module top;
  import uvm_pkg::*;
  class packet extends uvm_sequence_item;
    typedef uvm_object_registry#(packet) type_id;
    static function type_id get_type(); return null; endfunction
  endclass
  class plain extends uvm_object;
    static function uvm_object_registry#(plain) get_type(); return null; endfunction
  endclass
  class nested_seq extends uvm_sequence#(packet);
    static function uvm_object_registry#(nested_seq) get_type(); return null; endfunction
  endclass
  class unknown_wrapper extends uvm_object;
    static function uvm_object_wrapper get_type(); return null; endfunction
  endclass
  class producer extends uvm_sequence#(packet);
    task body();
      nested_seq child;
      uvm_sequence_base base;
      packet item;
      uvm_sequence_item handle;
      uvm_object_wrapper wrapper;
      string key;
'''
END = '''
    endtask
  endclass
  producer p;
  initial p = new;
endmodule
'''

ITEM = 'KL-UVM-006'
DEFAULT = 'KL-UVM-007'
OPTIONS = ('--profile', 'tb', '--check', ITEM, '--check', DEFAULT)


def setting(value, key='"default_sequence"', db_type='uvm_object_wrapper'):
    return f'uvm_config_db#({db_type})::set(null, "sqr.main_phase", {key}, {value});'


class UvmSequencesTest(CliTestCase):
    def inspect(self, code, rule, marked):
        src = LIBRARY + code + END
        path = self.write(src)
        other = DEFAULT if rule == ITEM else ITEM
        self.assertTrue(self.check(0, '--profile', 'tb', '--check', other, path)['clean'])
        result = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(result), [rule])
        finding, = result['findings']
        self.assertEqual(finding['severity'], 'advice')
        self.assertEqual(finding['evidence']['package'], 'uvm_pkg')
        self.assertEqual(span(src.encode(), finding['location']), marked)
        self.assertTrue(finding['relatedLocations'])
        return finding['evidence']

    def test_item_argument(self):
        for method in ('start_item', 'finish_item'):
            for arg, cls in [('null', 'null'), ('child', 'nested_seq'), ('base', 'uvm_sequence_base')]:
                with self.subTest(method=method, arg=arg):
                    ev = self.inspect(f'{method}({arg});', ITEM, arg)
                    self.assertEqual(ev['method'], method)
                    self.assertEqual(ev['argumentKind'], 'null' if arg == 'null' else 'sequence')
                    self.assertEqual(ev['argumentType'], cls)

    def test_named_arguments(self):
        self.inspect('start_item(.prio(1), .item(child));', ITEM, 'child')

    def test_item_controls(self):
        code = '''start_item(item, 1, null);
                  finish_item(item);
                  handle = child;
                  start_item(handle);
                  finish_item(handle);'''
        self.assertTrue(self.check(0, *OPTIONS, self.write(LIBRARY + code + END))['clean'])

    def test_branch_for_items(self):
        # `uvm_do and `uvm_send test the object before they treat it as an item.
        for code in ('if (child.is_item()) begin start_item(child); finish_item(child); end',
                     'if (!child.is_item()) base = child; else start_item(child);',
                     'if (list[1].is_item()) start_item(list[1]);',
                     'if (child.is_item()) begin if (item == null) start_item(child); end'):
            with self.subTest(code=code):
                path = self.write(LIBRARY + 'nested_seq list[2];' + code + END)
                self.assertEqual(self.check(0, *OPTIONS, path)['findings'], [])

    def test_branch_with_combined_conditions(self):
        for code in ('if (child != null && child.is_item()) start_item(child);',
                     'if (child.is_item() && item != null && key != "") start_item(child);',
                     'if (child == null || !child.is_item()) base = child; else start_item(child);',
                     'if (!(child == null || !child.is_item())) start_item(child);',
                     'if (child != null &&& child.is_item()) start_item(child);',
                     'if (child.is_item() && other.is_item()) begin start_item(child); '
                     'finish_item(other); end'):
            with self.subTest(code=code):
                path = self.write(LIBRARY + 'nested_seq other;' + code + END)
                self.assertEqual(self.check(0, *OPTIONS, path)['findings'], [])

    def test_combined_conditions_that_prove_nothing(self):
        for code in ('if (child == null || child.is_item()) start_item(child);',
                     'if (child != null && !child.is_item()) base = null; else start_item(child);',
                     'if (child != null && other.is_item()) start_item(child);',
                     'if (!(child != null && child.is_item())) start_item(child);',
                     'if (child != null &&& !child.is_item()) base = null; else start_item(child);',
                     'if (child != null && child.is_item()) base = null; start_item(child);'):
            with self.subTest(code=code):
                self.inspect('nested_seq other;' + code, ITEM, 'child')

    def test_branch_that_proves_nothing(self):
        for code, marked in (
                ('if (!child.is_item()) start_item(child);', 'child'),
                ('if (child.is_item()) base = null; else start_item(child);', 'child'),
                ('if (other.is_item()) start_item(child);', 'child'),
                ('if (child.is_item()) start_item(null);', 'null'),
                ('if (list[0].is_item()) start_item(list[1]);', 'list[1]'),
                # A sequence of another type also fails a cast to nested_seq.
                ('if (!$cast(other, base)) start_item(base);', 'base'),
                ('if (child.is_item()) item = null; start_item(child);', 'child')):
            with self.subTest(code=code):
                self.inspect('nested_seq other, list[2];' + code, ITEM, marked)

    def test_cast_to_a_sequence(self):
        # slang already knows that this cast succeeds and reports it.
        cast = 'slang/dynamic-cast-const'
        for code, expected in (
                ('if (!$cast(base, child)) begin start_item(child); finish_item(child); end', [cast]),
                ('if ($cast(base, child)) base = null; else finish_item(child);', [cast]),
                ('if ($cast(base, child)) start_item(child);', [cast, ITEM]),
                ('if (!$cast(base, child)) start_item(base);', [cast, ITEM])):
            with self.subTest(code=code):
                report = self.check(1, *OPTIONS, self.write(LIBRARY + code + END))
                self.assertCountEqual(ids(report), expected)

    def test_default_wrapper(self):
        for cls in ('packet', 'plain'):
            with self.subTest(cls=cls):
                expr = f'{cls}::get_type()'
                ev = self.inspect(setting(expr), DEFAULT, expr)
                self.assertEqual(ev['field'], 'default_sequence')
                self.assertEqual(ev['registeredType'], cls)

    def test_default_controls(self):
        for code in [setting('nested_seq::get_type()'), setting('null'), setting('wrapper'),
                     setting('unknown_wrapper::get_type()'), setting('packet::get_type()', 'key'),
                     setting('packet::get_type()', '"other"'), setting('child', db_type='nested_seq')]:
            with self.subTest(code=code):
                self.assertTrue(self.check(0, *OPTIONS, self.write(LIBRARY + code + END))['clean'])

    def test_other_package_and_signatures(self):
        body = 'start_item(null); finish_item(child); ' + setting('packet::get_type()')
        src = LIBRARY + body + END
        self.assertTrue(self.check(0, '--profile', 'tb', self.write(src))['clean'])
        for other in [src.replace('uvm_pkg', 'app_pkg'),
                      src.replace('uvm_sequence_item item,', 'uvm_object item,')
                         .replace('string key, T value', 'string key, uvm_object value')]:
            self.assertTrue(self.check(0, *OPTIONS, self.write(other))['clean'])


if __name__ == '__main__':
    unittest.main()
