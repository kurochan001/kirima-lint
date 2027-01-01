# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check the rules from the kirimasim-uvm-tests results against stand-in declarations."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

PAREN, HIDDEN, RESET, ELAB, CODEC, MAM, ABORT = (
    'KL-TB-054', 'KL-UVM-025', 'KL-UVM-026', 'KL-UVM-027', 'KL-UVM-028', 'KL-UVM-029',
    'KL-UVM-030')
PKG = """package uvm_pkg;
  class uvm_report_object;
    function void set_report_severity_id_override(int cur, string id, int sev); endfunction
    function void set_report_severity_id_action(int sev, string id, int act); endfunction
    function void set_report_severity_id_verbosity(int sev, string id, int v); endfunction
    function void set_report_severity_override(int cur, int sev); endfunction
    function void reset_report_handler(); endfunction
    virtual function void uvm_report_error(string id, string msg, int v = 0); endfunction
    virtual function void uvm_report_fatal(string id, string msg, int v = 0); endfunction
  endclass
  class uvm_phase; endclass
  class uvm_component extends uvm_report_object;
    virtual function void build_phase(uvm_phase phase); endfunction
    virtual function void end_of_elaboration_phase(uvm_phase phase); endfunction
    virtual function void pre_abort(); endfunction
  endclass
  class uvm_reg_cbs;
    virtual function void encode(ref int data[]); endfunction
    virtual function void decode(ref int data[]); endfunction
    virtual function void post_predict(); endfunction
  endclass
  class uvm_run_test_callback;
    virtual function void pre_abort(); endfunction
  endclass
  class uvm_resource_pool;
    function int lookup_regex(string re, string scope); return 0; endfunction
    extern function int lookup_scope(string scope);
    virtual function int lookup_name(string name); return 0; endfunction
    static function uvm_resource_pool get(); return null; endfunction
    local function void m_private(); endfunction
  endclass
  function int uvm_resource_pool::lookup_scope(string scope); return 0; endfunction
  class uvm_mem_mam;
    typedef enum {GREEDY, THRIFTY} alloc_mode_e;
    typedef enum {BROAD, NEARBY} locality_e;
  endclass
  class uvm_mem_mam_cfg;
    rand uvm_mem_mam::alloc_mode_e mode;
    rand uvm_mem_mam::locality_e locality;
  endclass
  class library_pool extends uvm_resource_pool;
    function int lookup_regex(string re, string scope); return 1; endfunction
  endclass
endpackage
"""


class UvmSuiteTest(CliTestCase):
    def inspect(self, rule, body, expected=(), severity='advice'):
        source = PKG + body
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(1 if expected and severity == 'warning' else 0,
                            '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(result), [rule] * len(expected))
        for f, code in zip(result['findings'], expected):
            self.assertEqual(f['severity'], severity)
            self.assertEqual(span(source.encode(), f['location']), code)
        return [f['evidence'] for f in result['findings']]

    def test_parenthesized_member(self):
        body = """module demo;
  typedef struct { int a; } pair_t;
  class item; int owner; int arr[]; function int get(); return owner; endfunction endclass
  class holder;
    item r;
    pair_t s;
    function void f();
      int n;
      (this.r).owner = 1;
      (r).arr[1] = 2;
      (r).owner++;
      n = (r).owner;
      n = (s).a;
      this.r.owner = 1;
      n = (r).get();
      n = (r).arr.size();
      n = r.owner;
    endfunction
  endclass
endmodule
"""
        # A method call on a parenthesized primary is valid (A.8.2). A property
        # selected before the call is not.
        evidence = self.inspect(PAREN, body, ['(this.r).owner', '(r).arr', '(r).owner',
                                              '(r).owner', '(s).a', '(r).arr'], 'warning')
        self.assertEqual([e['access'] for e in evidence],
                         ['write', 'write', 'write', 'read', 'read', 'read'])
        self.assertEqual([e['member'] for e in evidence],
                         ['owner', 'arr', 'owner', 'owner', 'a', 'arr'])
        self.assertTrue(all('macro' not in e for e in evidence))

    def test_parenthesized_member_in_macro(self):
        body = """`define SET_OWNER(R, V) if ((R) != null) (R).owner = (V);
`define PLAIN_OWNER(R, V) if ((R) != null) R.owner = (V);
module demo;
  class item; int owner; endclass
  class holder;
    item r;
    function void f();
      `SET_OWNER(this.r, 1)
      `SET_OWNER(r, 2)
      `PLAIN_OWNER(this.r, 3)
    endfunction
  endclass
endmodule
"""
        evidence = self.inspect(PAREN, body, ['`SET_OWNER(this.r, 1)', '`SET_OWNER(r, 2)'],
                                'warning')
        self.assertEqual(evidence, [{'access': 'write', 'macro': 'SET_OWNER', 'member': 'owner'}] * 2)

    def test_library_sites_count_as_external(self):
        lib = self.write(PKG.replace('endpackage', """  class item; int owner; endclass
  class holder;
    item r;
    function void f(); (r).owner = 1; endfunction
  endclass
endpackage"""), 'lib/uvm_pkg.sv')
        top = self.write('module top; import uvm_pkg::*; endmodule\n', 'top.sv')
        result = self.check(1, '--profile', 'tb', '--check', PAREN, '--external-dir', 'lib',
                            lib, top)
        self.assertEqual(ids(result), [PAREN])
        self.assertEqual(result['findings'][0]['scope'], 'external')

    def test_hidden_library_method(self):
        body = """`define LOCAL_LOOKUP function int lookup_regex(string re, string scope); return 3; endfunction
module demo;
  import uvm_pkg::*;
  class by_macro extends uvm_resource_pool;
    `LOCAL_LOOKUP
  endclass
  class pool extends uvm_resource_pool;
    function int lookup_regex(string re, string scope); return 1; endfunction
    virtual function int lookup_scope(string scope); return 1; endfunction
    function int lookup_name(string name); return 1; endfunction
    static function uvm_resource_pool get(); return null; endfunction
    function void m_private(); endfunction
    function void pre_randomize(); endfunction
    function new(); endfunction
  endclass
  class deeper extends pool;
    function int lookup_regex(string re, string scope); return 2; endfunction
  endclass
endmodule
"""
        evidence = self.inspect(HIDDEN, body, ['lookup_regex', 'lookup_scope'])
        self.assertEqual(evidence, [
            {'base': 'uvm_resource_pool', 'class': 'pool', 'method': 'lookup_regex'},
            {'base': 'uvm_resource_pool', 'class': 'pool', 'method': 'lookup_scope'}])

    def test_reset_after_severity_and_id_settings(self):
        body = """module demo;
  import uvm_pkg::*;
  class comp extends uvm_component;
    function void build_phase(uvm_phase phase);
      set_report_severity_id_verbosity(0, "A", 100);
      reset_report_handler();
    endfunction
  endclass
  initial begin
    automatic uvm_report_object ro = new;
    automatic uvm_report_object other = new;
    ro.set_report_severity_id_override(2, "A", 1);
    ro.set_report_severity_id_action(2, "B", 1);
    ro.reset_report_handler();
    ro.reset_report_handler();
    other.set_report_severity_override(2, 1);
    other.reset_report_handler();
    other.set_report_severity_id_action(2, "A", 1);
    ro.reset_report_handler();
    other = ro;
    other.reset_report_handler();
  end
endmodule
"""
        evidence = self.inspect(RESET, body, ['reset_report_handler()',
                                              'ro.reset_report_handler()'])
        self.assertEqual(evidence, [
            {'object': 'this', 'setting': 'set_report_severity_id_verbosity'},
            {'object': 'ro', 'setting': 'set_report_severity_id_override'}])

    def test_error_in_end_of_elaboration(self):
        body = """module demo;
  import uvm_pkg::*;
  class comp extends uvm_component;
    bit ok;
    function void end_of_elaboration_phase(uvm_phase phase);
      if (!ok) uvm_report_error("CFG", "missing");
      if (!ok) uvm_report_fatal("CFG", "missing");
    endfunction
    function void build_phase(uvm_phase phase);
      uvm_report_error("CFG", "missing");
    endfunction
  endclass
  class leaf extends comp;
    function void end_of_elaboration_phase(uvm_phase phase);
      super.end_of_elaboration_phase(phase);
      this.uvm_report_error("LEAF", "bad");
    endfunction
  endclass
  class helper extends uvm_report_object;
    function void end_of_elaboration_phase(uvm_phase phase);
      uvm_report_error("CFG", "missing");
    endfunction
  endclass
  class gated extends uvm_component;
    localparam bit ENABLED = 0;
    function void end_of_elaboration_phase(uvm_phase phase);
      if (ENABLED) uvm_report_error("OFF", "never");
    endfunction
  endclass
  class checked extends uvm_component;
    int depth;
    function void check_config();
      uvm_report_error("CFG", "first");
      uvm_report_error("CFG", "second");
      if (depth > 0) check_config();
    endfunction
    function void note(); endfunction
    function void end_of_elaboration_phase(uvm_phase phase);
      note();
      this.check_config();
    endfunction
  endclass
endmodule
"""
        evidence = self.inspect(ELAB, body, ['uvm_report_error("CFG", "missing")',
                                             'this.uvm_report_error("LEAF", "bad")',
                                             'this.check_config()'])
        self.assertEqual(evidence, [{'class': 'comp', 'phase': 'end_of_elaboration_phase'},
                                    {'class': 'leaf', 'phase': 'end_of_elaboration_phase'},
                                    {'class': 'checked', 'phase': 'end_of_elaboration_phase',
                                     'via': 'check_config'}])

    def test_codec_override(self):
        body = """module demo;
  import uvm_pkg::*;
  class cbs extends uvm_reg_cbs;
    function void encode(ref int data[]); data[0] = 1; endfunction
    extern function void decode(ref int data[]);
    function void post_predict(); endfunction
  endclass
  function void cbs::decode(ref int data[]); endfunction
  class codec;
    virtual function void encode(ref int data[]); endfunction
  endclass
endmodule
"""
        evidence = self.inspect(CODEC, body, ['encode', 'decode'])
        self.assertEqual(evidence, [{'class': 'cbs', 'method': 'encode'},
                                    {'class': 'cbs', 'method': 'decode'}])

    def test_mam_modes(self):
        body = """module demo;
  import uvm_pkg::*;
  typedef enum {THRIFTY_MODE, NEARBY} local_e;
  initial begin
    automatic uvm_mem_mam_cfg cfg = new;
    automatic local_e mode = NEARBY;
    cfg.mode = uvm_mem_mam::THRIFTY;
    cfg.locality = uvm_mem_mam::NEARBY;
    cfg.mode = uvm_mem_mam::GREEDY;
    cfg.locality = uvm_mem_mam::BROAD;
    void'(cfg.randomize() with { locality == uvm_mem_mam::NEARBY; });
  end
endmodule
"""
        evidence = self.inspect(MAM, body, ['uvm_mem_mam::THRIFTY', 'uvm_mem_mam::NEARBY',
                                            'uvm_mem_mam::NEARBY'])
        self.assertEqual(evidence, [{'field': 'mode', 'value': 'THRIFTY'},
                                    {'field': 'locality', 'value': 'NEARBY'},
                                    {'field': 'locality', 'value': 'NEARBY'}])

    def test_pre_abort_callback(self):
        body = """module demo;
  import uvm_pkg::*;
  class callback extends uvm_run_test_callback;
    function void pre_abort(); endfunction
  endclass
  class comp extends uvm_component;
    function void pre_abort(); endfunction
  endclass
endmodule
"""
        evidence = self.inspect(ABORT, body, ['pre_abort'])
        self.assertEqual(evidence, [{'class': 'callback', 'method': 'pre_abort'}])

    def test_japanese_messages_and_profiles(self):
        path = self.write(PKG + """module demo;
  import uvm_pkg::*;
  class callback extends uvm_run_test_callback;
    function void pre_abort(); endfunction
  endclass
endmodule
""")
        en = self.check(0, '--profile', 'tb', '--check', ABORT, path)
        ja = self.check(0, '--profile', 'tb', '--check', ABORT, '--lang', 'ja', path)
        self.assertNotEqual(en['findings'][0]['message'], ja['findings'][0]['message'])
        self.assertIn('F.7.3.2', ja['findings'][0]['message'])
        for rule in (PAREN, HIDDEN, RESET, ELAB, CODEC, MAM, ABORT):
            with self.subTest(rule=rule):
                self.check(2, '--profile', 'rtl', '--check', rule, path)


if __name__ == '__main__':
    unittest.main()
