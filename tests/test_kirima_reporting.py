# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check reporting limits and response queue settings on bound UVM functions."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

SHOW, ENABLE, DEPTH = 'KL-UVM-013', 'KL-UVM-014', 'KL-UVM-015'
METHODS = {SHOW: 'set_show_max', ENABLE: 'set_response_queue_error_report_enabled',
           DEPTH: 'set_response_queue_depth'}
PREFIX = """package uvm_pkg;
  class uvm_comparer;
    virtual function void set_show_max(int unsigned show_max); endfunction
  endclass
  class uvm_sequence_base;
    function void set_response_queue_error_report_enabled(bit value); endfunction
    function void set_response_queue_depth(int value); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class seq_type extends uvm_sequence_base; endclass
  seq_type seq;
  uvm_comparer cmp;
  localparam int ZERO = 0;
  int depth;
  bit enabled;
  int unsigned limit;
  initial begin
    seq = new();
    cmp = new();
"""
SUFFIX = """
  end
endmodule
"""


class KirimaReportingTest(CliTestCase):
    def inspect(self, body, expected=None, arg=None, prefix=PREFIX, checks=METHODS):
        source = prefix + body + SUFFIX
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        opts = [opt for rule in checks for opt in ('--check', rule)]
        result = self.check(0, '--profile', 'tb', *opts, path)
        self.assertEqual(ids(result), [expected] if expected else [])
        if expected:
            f, = result['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(source.encode(), f['location']), arg)
            owner = 'uvm_comparer' if expected == SHOW else 'uvm_sequence_base'
            self.assertEqual(f['evidence'], {'package': 'uvm_pkg', 'class': owner,
                                             'method': METHODS[expected], 'value': 0})
            related, = f['relatedLocations']
            self.assertEqual(related['line'], {SHOW: 3, ENABLE: 6, DEPTH: 7}[expected])

    def test_limits_after_binding(self):
        for rule, obj, formal, arg in (
            (SHOW, 'cmp', 'show_max', '0'), (SHOW, 'cmp', 'show_max', "32'h0"),
            (ENABLE, 'seq', 'value', "1'b0"), (ENABLE, 'seq', 'value', "'0"),
            (DEPTH, 'seq', 'value', 'ZERO'), (DEPTH, 'seq', 'value', '3 - 3'),
        ):
            with self.subTest(rule=rule, arg=arg):
                call = f'{obj}.{METHODS[rule]}(.{formal}({arg}));'
                self.inspect(call, rule, arg)
                self.inspect(call, checks=set(METHODS) - {rule})

    def test_nonzero_unknown_and_runtime_values(self):
        self.inspect("""
    cmp.set_show_max(1);
    cmp.set_show_max(limit);
    cmp.set_show_max(32'hx);
    seq.set_response_queue_error_report_enabled(1);
    seq.set_response_queue_error_report_enabled(enabled);
    seq.set_response_queue_error_report_enabled(1'bz);
    seq.set_response_queue_depth(-1);
    seq.set_response_queue_depth(8);
    seq.set_response_queue_depth(32'shx);
    seq.set_response_queue_depth(depth);
""")

    def test_package_and_declaration_identity(self):
        calls = """
    cmp.set_show_max(0);
    seq.set_response_queue_error_report_enabled(0);
    seq.set_response_queue_depth(0);
"""
        self.inspect(calls, prefix=PREFIX.replace('uvm_pkg', 'other_pkg'))
        self.inspect(calls, prefix=PREFIX.replace('uvm_sequence_base', 'other_sequence')
                     .replace('uvm_comparer', 'other_comparer'))
        self.inspect(calls, prefix=PREFIX.replace('int unsigned show_max', 'int show_max')
                     .replace('bit value', 'logic value')
                     .replace('depth(int value)', 'depth(int unsigned value)'))

    def test_derived_method_with_same_name(self):
        prefix = PREFIX.replace('extends uvm_sequence_base; endclass',
                                'extends uvm_sequence_base;\n'
                                '    function void set_response_queue_depth(int value); endfunction\n'
                                '  endclass')
        self.inspect('seq.set_response_queue_depth(0);', prefix=prefix)


if __name__ == '__main__':
    unittest.main()
