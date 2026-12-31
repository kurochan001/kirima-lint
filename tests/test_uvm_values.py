# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Bound UVM operation flags and field widths, using independent declarations."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

# Deliberately move a flag past bit 63 and use a nondefault stream width.
PREFIX = '''package uvm_pkg;
  typedef bit [79:0] flags_t;
  localparam flags_t UVM_COPY = 80'b1, UVM_COMPARE = 80'b1 << 2,
                     UVM_PRINT = 80'b1 << 4, UVM_RECORD = 80'b1 << 6,
                     UVM_PACK = 80'b1 << 8, UVM_UNPACK = 80'b1 << 70,
                     UVM_SET = 80'b1 << 11;
  class uvm_object; endclass
  class uvm_policy; endclass
  class uvm_field_op;
    function void set(flags_t op_type, uvm_policy policy=null, uvm_object rhs=null);
    endfunction
  endclass
  typedef logic signed [63:0] word_t;
  typedef logic signed [127:0] stream_t;
  class uvm_packer;
    function void pack_field_int(word_t value, int size); endfunction
    function void pack_field(stream_t value, int size); endfunction
    function word_t unpack_field_int(int size); return '0; endfunction
    function stream_t unpack_field(int size); return '0; endfunction
  endclass
endpackage
module test;
  import uvm_pkg::*;
  class user_packer extends uvm_packer; endclass
  user_packer p;
  uvm_field_op op;
  flags_t dynamic_flags;
  int dynamic_size;
  stream_t stream;
  word_t word_value;
  localparam flags_t COMBINED = UVM_PACK | UVM_UNPACK;
  initial begin
'''
SUFFIX = '\n  end\nendmodule\n'
FLAGS, WIDTH = 'KL-UVM-004', 'KL-UVM-005'
OPTIONS = ('--profile', 'tb', '--check', FLAGS, '--check', WIDTH)


class UvmValuesTest(CliTestCase):
    def inspect(self, body, rule, arg):
        src = PREFIX + body + SUFFIX
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, *OPTIONS, path)
        self.assertEqual(ids(result), [rule])
        item, = result['findings']
        self.assertEqual(item['severity'], 'advice')
        self.assertEqual(span(src.encode(), item['location']), arg)
        self.assertTrue(item['relatedLocations'])
        return item['evidence']

    def test_combined_operations(self):
        for expr, names in [('UVM_COPY | UVM_COMPARE', ['UVM_COPY', 'UVM_COMPARE']),
                            ("80'h005", ['UVM_COPY', 'UVM_COMPARE']),
                            ('COMBINED', ['UVM_PACK', 'UVM_UNPACK']),
                            ('UVM_SET | UVM_RECORD | UVM_PRINT',
                             ['UVM_PRINT', 'UVM_RECORD', 'UVM_SET'])]:
            with self.subTest(expr=expr):
                evidence = self.inspect(f'op.set({expr});', FLAGS, expr)
                self.assertEqual(evidence, {'package': 'uvm_pkg', 'class': 'uvm_field_op',
                                            'method': 'set', 'operations': names})

    def test_operation_controls(self):
        src = PREFIX + '''
    op.set(UVM_RECORD);
    op.set(UVM_PRINT | UVM_PRINT);
    op.set(UVM_COPY | (80'b1 << 7));
    op.set(dynamic_flags);
    op.set(80'hx005);
    op.set('0);
''' + SUFFIX
        self.assertEqual(ids(self.check(0, *OPTIONS, self.write(src))), [])
        # Aliases cannot turn one selected bit into two operations.
        decl = PREFIX.replace("80'b1 << 2,", "80'b1,")
        self.assertEqual(ids(self.check(0, *OPTIONS, self.write(
            decl + 'op.set(UVM_COMPARE | UVM_COPY);' + SUFFIX))), [])

    def test_width_and_span(self):
        for method, expr, size, limit in [('pack_field_int', '65', 65, 64),
                                          ('pack_field_int', '128', 128, 64),
                                          ('pack_field', '$bits(stream) + 1', 129, 128),
                                          ('unpack_field_int', '60 + 5', 65, 64),
                                          ('unpack_field', '129', 129, 128)]:
            with self.subTest(method=method, size=size):
                var = 'word_value' if limit == 64 else 'stream'
                if method.startswith('pack'):
                    body = f'p.{method}(.size({expr}), .value({var}));'
                else:
                    body = f'{var} = p.{method}({expr});'
                evidence = self.inspect(body, WIDTH, expr)
                self.assertEqual(evidence, {'package': 'uvm_pkg', 'class': 'uvm_packer',
                                            'method': method, 'size': size, 'capacity': limit})

    def test_width_controls(self):
        src = PREFIX + '''
    p.pack_field_int(word_value, 64);
    p.pack_field(stream, 128);
    p.pack_field_int(word_value, dynamic_size);
    p.pack_field_int(word_value, 32'shx041);
    word_value = p.unpack_field_int(64);
    stream = p.unpack_field(128);
    stream = p.unpack_field(dynamic_size);
    p.pack_field_int(word_value, -1);
''' + SUFFIX
        self.assertEqual(ids(self.check(0, *OPTIONS, self.write(src))), [])

    def test_constant_width_dispatch(self):
        # Both library versions select the wide packing API for 97 bits.
        # The narrow fallback is present in the AST but never executes.
        src = PREFIX + """    `define SEND(W) if ((W) <= $bits(word_t)) p.pack_field_int('0, W); else p.pack_field('0, W);
    `SEND(97)
    `SEND(33)
    if (1) begin
      if (0) p.pack_field_int('0, 97);
    end else p.pack_field_int('0, 97);
    if (dynamic_size > 0) p.pack_field_int('0, 97);
    if (0) p.pack_field_int('0, 97); else p.pack_field_int('0, 98);
    p.pack_field_int('0, 99);
""" + SUFFIX
        r = self.check(0, '--profile', 'tb', '--check', 'KL-UVM-005', self.write(src))
        self.assertEqual([f['evidence']['size'] for f in r['findings']], [97, 98, 99])

    def test_binding_and_options(self):
        src = PREFIX + 'op.set(COMBINED); p.pack_field_int(word_value, 65);' + SUFFIX
        for rule in (FLAGS, WIDTH):
            self.assertEqual(ids(self.check(0, '--profile', 'tb', '--check', rule,
                                             self.write(src))), [rule])
        for control in (src.replace('uvm_pkg', 'other_pkg'),
                        src.replace('uvm_field_op', 'other_op').replace('uvm_packer', 'other_pack'),
                        src.replace(', uvm_object rhs=null', '').replace('int size', 'longint size')):
            self.assertEqual(ids(self.check(0, *OPTIONS, self.write(control))), [])


if __name__ == '__main__':
    unittest.main()
