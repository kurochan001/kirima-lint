# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""UVM registration exclusions, pipeline drain and sequencer arbitration."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

EXCLUSION, DRAIN, FIFO = 'KL-UVM-022', 'KL-UVM-023', 'KL-UVM-024'
REG = """package uvm_pkg;
  class uvm_resource_db #(type T = bit);
    static function void set(string scope, string name, T val); endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial uvm_resource_db#(bit)::set("REG::dut.scratch", "NO_REG_TESTS", 1);
endmodule
"""
QUEUE = """package uvm_pkg;
  class uvm_object; endclass
  class uvm_phase;
    function void raise_objection(uvm_object obj); endfunction
    function void drop_objection(uvm_object obj); endfunction
  endclass
  class uvm_component extends uvm_object; endclass
endpackage
module demo;
  import uvm_pkg::*;
  class test extends uvm_component;
    int pending[$], value;
    task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      repeat (8) begin
        pending.push_back(value);
        if (pending.size() == 2) value = pending.pop_front();
      end
      phase.drop_objection(this);
    endtask
  endclass
endmodule
"""
ARB = """package uvm_pkg;
  typedef enum {UVM_SEQ_ARB_FIFO, UVM_SEQ_ARB_STRICT_FIFO} mode_t;
  class uvm_sequencer_base;
    function void set_arbitration(mode_t mode); endfunction
  endclass
  class uvm_sequence_base;
    task start(uvm_sequencer_base seqr, uvm_sequence_base parent = null,
               int priority_value = -1); endtask
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  initial begin
    automatic uvm_sequence_base a = new(), b = new();
    automatic uvm_sequencer_base sqr = new();
    sqr.set_arbitration(UVM_SEQ_ARB_FIFO);
    fork
      a.start(sqr, null, 100);
      b.start(sqr, null, 200);
    join
  end
endmodule
"""
HELPER = """package uvm_pkg;
  class uvm_object; endclass
  class uvm_reg extends uvm_object;
    function string get_full_name(); return "dut.scratch"; endfunction
  endclass
  class uvm_resource_db #(type T = bit);
    static function void set(string scope, string name, T val, uvm_object obj = null);
    endfunction
  endclass
endpackage
module demo;
  import uvm_pkg::*;
  class test extends uvm_object;
    uvm_reg scratch;
    function void exclude(uvm_reg r, string name);
      uvm_resource_db#(bit)::set({"REG::", r.get_full_name()}, name, 1, this);
      $display("%s", name);
    endfunction
    task body();
      exclude(scratch, "NO_REG_TESTS");
    endtask
  endclass
endmodule
"""


class VerifyUvmTest(CliTestCase):
    def inspect(self, src, rule, mark=None):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(report), [rule] if mark else [])
        if mark:
            f, = report['findings']
            self.assertEqual(span(src.encode(), f['location']), mark)
            self.assertEqual(f['severity'], 'advice')
            self.assertTrue(f['relatedLocations'])
            return f['evidence']

    def test_all_register_tests(self):
        for src in (REG, REG.replace('1);', '0);'), HELPER):
            with self.subTest(src=src):
                e = self.inspect(src, EXCLUSION, '"NO_REG_TESTS"')
                self.assertEqual(e['viaHelper'], src == HELPER)
                self.assertEqual(e['resource'], 'NO_REG_TESTS')

    def test_narrow_or_unrelated_exclusions(self):
        for src in (REG.replace('NO_REG_TESTS', 'NO_REG_BIT_BASH_TEST'),
                    REG.replace('NO_REG_TESTS', 'NO_REG_ACCESS_TEST'),
                    REG.replace('REG::', 'OTHER::'),
                    REG.replace('#(bit)', '#(int)'),
                    HELPER.replace('REG::', 'TEST::'),
                    HELPER.replace('}, name,', '}, "NO_REG_ACCESS_TEST",'),
                    HELPER.replace('NO_REG_TESTS', 'NO_REG_ACCESS_TEST')):
            with self.subTest(src=src):
                self.inspect(src, EXCLUSION)

    def test_pipeline(self):
        for src in (QUEUE, QUEUE.replace('repeat (8)', 'for (int i=0; i<8; ++i)'),
                    QUEUE.replace('== 2', '>= 3')):
            with self.subTest(src=src):
                e = self.inspect(src, DRAIN, 'phase.drop_objection(this)')
                self.assertEqual(e['queue'], 'pending')
                self.assertEqual(e['threshold'], 3 if '>= 3' in src else 2)

    def test_comparison_helper(self):
        src = QUEUE.replace('value = pending.pop_front();', 'compare_result();').replace(
            '    task run_phase', '''    function void compare_result();
      int want = pending.pop_front();
      if (value != want) $error("wrong result");
    endfunction
    task run_phase''').replace('if (pending', '#1; if (pending')
        self.inspect(src, DRAIN, 'phase.drop_objection(this)')
        self.inspect(src.replace('phase.drop', 'repeat (1) compare_result(); phase.drop'), DRAIN)
        self.inspect(src.replace('if (value != want)', 'value = pending.pop_front(); '
                                 'if (value != want)'), DRAIN)

    def test_pipeline_controls(self):
        for src in (QUEUE.replace('phase.drop', 'value = pending.pop_front(); phase.drop'),
                    QUEUE.replace('phase.drop', 'while (pending.size() > 0) value = '
                                  'pending.pop_front(); phase.drop'),
                    QUEUE.replace('repeat (8)', 'repeat (0)'),
                    QUEUE.replace('repeat (8)', 'fork #1 value = pending.pop_front(); '
                                  'join_none repeat (8)'),
                    QUEUE.replace('uvm_component;', 'uvm_object;'),
                    QUEUE.replace('pending.push', 'pending.delete(); pending.push'),
                    QUEUE.replace('== 2', '== 1'),
                    QUEUE.replace('== 2', '== value'),
                    QUEUE.replace('run_phase', 'other_task'),
                    QUEUE.replace('pending[$]', 'other[$], pending[$]').replace(
                        'pending.pop_front()', 'other.pop_front()')):
            with self.subTest(src=src):
                self.inspect(src, DRAIN)

    def test_fifo_priority(self):
        for src in (ARB, ARB.replace('    sqr.set_arbitration(UVM_SEQ_ARB_FIFO);', '')):
            with self.subTest(src=src):
                e = self.inspect(src, FIFO, '200')
                self.assertEqual(e['firstPriority'], 100)
                self.assertEqual(e['otherPriority'], 200)
                self.assertEqual(e['sequencer'], 'sqr')

    def test_other_arbitration(self):
        for src in (ARB.replace('(UVM_SEQ_ARB_FIFO)', '(UVM_SEQ_ARB_STRICT_FIFO)'),
                    ARB.replace('fork', '').replace('join', ''),
                    ARB.replace('200', '100'),
                    ARB.replace('200', '-1'),
                    ARB.replace('b.start', 'a.start'),
                    ARB.replace('sqr = new();', 'sqr = new(), other = new();').replace(
                        'b.start(sqr', 'b.start(other'),
                    ARB.replace('    fork', '    sqr = new(); fork')):
            with self.subTest(src=src):
                self.inspect(src, FIFO)

    def test_user_package(self):
        for src, rule in ((REG, EXCLUSION), (QUEUE, DRAIN), (ARB, FIFO)):
            with self.subTest(rule=rule):
                self.inspect(src.replace('uvm_pkg', 'user_pkg'), rule)


if __name__ == '__main__':
    unittest.main()
