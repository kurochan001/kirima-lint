# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Library-bound TLM-2 and register sequence calls, with independent test doubles."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

LIB = '''package uvm_pkg;
  class provider; endclass
  class uvm_tlm_b_target_socket #(type T=int) extends provider;
    function void connect(provider p); endfunction
  endclass
  class uvm_tlm_nb_target_socket #(type T=int) extends provider;
    function void connect(provider p); endfunction
  endclass
  class uvm_tlm_b_passthrough_target_socket #(type T=int) extends provider;
    function void connect(provider p); endfunction
  endclass
  class uvm_tlm_b_initiator_socket #(type T=int) extends provider;
    function void connect(provider p); endfunction
  endclass
  class uvm_reg_sequence #(type T=int); endclass
  class uvm_reg_mem_built_in_seq extends uvm_reg_sequence#();
    function new(string name=""); endfunction
  endclass
endpackage
'''
BODY = '''module top;
  import uvm_pkg::*;
  typedef uvm_tlm_b_target_socket#() target_type;
  class derived_target extends target_type; endclass
  class own_connect extends target_type;
    function void connect(provider p); endfunction
  endclass
  class concrete extends uvm_reg_mem_built_in_seq;
    function new(); super.new("test"); endfunction
  endclass
  target_type t;
  uvm_tlm_nb_target_socket#() nb;
  derived_target inherited;
  own_connect custom;
  uvm_tlm_b_passthrough_target_socket#() relay;
  uvm_tlm_b_initiator_socket#() initiator;
  uvm_reg_mem_built_in_seq direct;
  concrete child;
  initial begin
'''
END = '\n  end\nendmodule\n'
OPTS = ('--profile', 'tb', '--check', 'KL-UVM-008', '--check', 'KL-UVM-009')


class UvmContractsTest(CliTestCase):
    def test_target_direction(self):
        for receiver, blocking in [('t', True), ('nb', False), ('inherited', True)]:
            with self.subTest(receiver=receiver):
                call = f'{receiver}.connect(relay)'
                src = LIB + BODY + f'    {call};' + END
                path = self.write(src)
                self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
                finding, = self.check(0, *OPTS, path)['findings']
                self.assertEqual(finding['ruleId'], 'KL-UVM-008')
                self.assertEqual(finding['severity'], 'advice')
                self.assertEqual(finding['evidence']['blocking'], blocking)
                self.assertEqual(span(src.encode(), finding['location']), call)
                self.assertEqual(len(finding['relatedLocations']), 1)

    def test_virtual_dispatcher(self):
        src = LIB + BODY + '    direct = new("test");' + END
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        finding, = self.check(0, *OPTS, path)['findings']
        self.assertEqual(finding['ruleId'], 'KL-UVM-009')
        self.assertEqual(span(src.encode(), finding['location']), 'new("test")')
        self.assertTrue(finding['evidence']['standardVirtual'])
        fixed = self.write(src.replace('class uvm_reg_mem_built_in_seq',
                                       'virtual class uvm_reg_mem_built_in_seq'))
        self.assertEqual(ids(self.check(2, *OPTS, fixed)), ['slang/NewVirtualClass'])

    def test_unrelated_package_and_lookalikes(self):
        calls = BODY + '    t.connect(relay); direct = new();' + END
        other = self.write((LIB + calls).replace('uvm_pkg', 'another_pkg'))
        self.assertEqual(ids(self.check(0, *OPTS, other)), [])
        names = LIB.replace('void connect(provider p)', 'void connect(int p)').replace(
            ' extends uvm_reg_sequence#()', '')
        path = self.write(names + BODY + '    t.connect(1); direct = new();' + END)
        self.assertEqual(ids(self.check(0, *OPTS, path)), [])

    def test_controls(self):
        calls = '''    child = new();
    direct = child;
    initiator.connect(t);
    relay.connect(t);
    custom.connect(relay);'''
        path = self.write(LIB + BODY + calls + END)
        self.assertEqual(ids(self.check(0, *OPTS, path)), [])

    def test_mixed_scope(self):
        lib = self.write(LIB, 'vendor/lib.sv')
        callers = BODY + '    t.connect(relay); direct = new();' + END
        tb = self.write(callers, 'tb/check.sv')
        rtl = self.write(callers.replace('module top;', 'module dut;'), 'rtl/model.sv')
        r = self.check(0, '--profile', 'mixed', '--tb-dir', 'tb', '--rtl-dir', 'rtl',
                       '--external-dir', 'vendor', *OPTS[2:], lib, tb, rtl)
        self.assertCountEqual(ids(r), ['KL-UVM-008', 'KL-UVM-009'])
        self.assertTrue(all(f['role'] == 'tb' for f in r['findings']))


if __name__ == '__main__':
    unittest.main()
