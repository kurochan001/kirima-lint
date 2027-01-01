# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Resolve RAL methods, struct fields and enum labels in the declaring package."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

FRONTDOOR, BITS, KIND = 'KL-UVM-016', 'KL-UVM-017', 'KL-UVM-018'
OPTIONS = ('--profile', 'tb', '--check', FRONTDOOR, '--check', BITS, '--check', KIND)
LIBRARY = """package uvm_pkg;
  class uvm_reg_frontdoor; endclass
  class uvm_reg_map; endclass
  class uvm_reg;
    function void set_frontdoor(uvm_reg_frontdoor ftdr, uvm_reg_map map = null,
                                string fname = "", int lineno = 0);
    endfunction
  endclass
  typedef enum { UVM_READ, UVM_WRITE, UVM_BURST_READ, UVM_BURST_WRITE } uvm_access_e;
  typedef struct { int n_bits; uvm_access_e kind; } uvm_reg_bus_op;
  typedef struct { int n_bits; uvm_access_e kind; } other_op;
  class uvm_reg_item;
    int n_bits;
    uvm_access_e kind;
  endclass
endpackage
module m;
  import uvm_pkg::*;
  typedef uvm_reg_bus_op bus_op_t;
  localparam int BYTE_BITS = 8;
"""
FRONT = LIBRARY + """  class derived extends uvm_reg; endclass
  derived r = new;
  uvm_reg_frontdoor fd = new;
  initial r.set_frontdoor(null);
endmodule
"""
BUS = LIBRARY + """  function automatic int bytes(bus_op_t op);
    return op.n_bits / 8;
  endfunction
endmodule
"""
DIRECTION = LIBRARY + """  function automatic bit write_op(bus_op_t op);
    return op.kind == UVM_BURST_WRITE;
  endfunction
endmodule
"""
CASE = LIBRARY + """  function automatic int classify(bus_op_t op);
    case (op.kind)
      UVM_READ: return 0;
      UVM_WRITE: return 1;
      UVM_BURST_READ: return 2;
      UVM_BURST_WRITE: return 3;
      default: return -1;
    endcase
  endfunction
endmodule
"""


class KirimaAdapterTest(CliTestCase):
    def inspect(self, src, *expected):
        path = self.write(src)
        # uvm_reg_bus_op.n_bits is signed. Preserve slang's separate warning for >>.
        warnings = ['slang/signed-logical-shift'] if ' >> ' in src else []
        code = int(bool(warnings))
        self.assertEqual(ids(self.check(code, '--profile', 'tb', path)), warnings)
        report = self.check(code, *OPTIONS, path)
        self.assertCountEqual(ids(report), [*warnings, *expected])
        hits = [f for f in report['findings'] if f['ruleId'] in expected]
        for f in hits:
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 1)
        return [(span(src.encode(), f['location']), f['evidence']) for f in hits]

    def test_register_null_frontdoor(self):
        for arg in ('null', 'null, null', '.map(null), .ftdr(null)'):
            src = FRONT.replace('set_frontdoor(null)', f'set_frontdoor({arg})')
            (site, evidence), = self.inspect(src, FRONTDOOR)
            self.assertEqual(site, 'null')
            self.assertEqual(evidence, {'package': 'uvm_pkg', 'class': 'uvm_reg',
                                        'method': 'set_frontdoor', 'argumentKind': 'null'})

    def test_frontdoor_controls(self):
        self.inspect(FRONT.replace('set_frontdoor(null)', 'set_frontdoor(fd, null)'))
        self.inspect(FRONT.replace('class uvm_reg;', 'class uvm_mem;')
                     .replace('extends uvm_reg;', 'extends uvm_mem;'))
        self.inspect(FRONT.replace('uvm_reg_frontdoor ftdr', 'uvm_reg_map ftdr'))

    def test_partial_byte(self):
        for op, n in [('/', '8'), ('/', 'BYTE_BITS'), ('>>', '3'), ('>>>', '3')]:
            with self.subTest(op=op, n=n):
                (site, ev), = self.inspect(BUS.replace('/ 8', f'{op} {n}'), BITS)
                self.assertEqual(site, op)
                self.assertEqual(ev, dict(package='uvm_pkg', type='uvm_reg_bus_op', member='n_bits',
                                          operator=op, bitsPerByte=8))

    def test_byte_controls(self):
        for expr in ('(op.n_bits + 7) / 8', '(op.n_bits + 7) >> 3', 'op.n_bits / 4',
                     'op.n_bits >> 2', 'op.n_bits % 8', '8 / op.n_bits'):
            with self.subTest(expr=expr):
                self.inspect(BUS.replace('op.n_bits / 8', expr))

    def test_comparison(self):
        for op in ('==', '!=', '===', '!=='):
            for side in ('op.kind OP UVM_BURST_WRITE', 'UVM_BURST_READ OP op.kind'):
                with self.subTest(op=op, side=side):
                    src = DIRECTION.replace('op.kind == UVM_BURST_WRITE', side.replace('OP', op))
                    (site, ev), = self.inspect(src, KIND)
                    self.assertEqual(site, 'UVM_BURST_WRITE' if 'WRITE' in side else 'UVM_BURST_READ')
                    self.assertEqual(ev, dict(package='uvm_pkg', type='uvm_reg_bus_op', member='kind',
                                              burstKind=site, beatKind=site.replace('BURST_', '')))

    def test_separate_and_grouped_labels(self):
        hits = self.inspect(CASE, KIND, KIND)
        self.assertEqual([site for site, _ in hits], ['UVM_BURST_READ', 'UVM_BURST_WRITE'])
        grouped = CASE.replace('UVM_READ: return 0;', 'UVM_READ, UVM_BURST_READ: return 0;')
        grouped = grouped.replace('UVM_BURST_READ: return 2;', '')
        (site, _), = self.inspect(grouped, KIND)
        self.assertEqual(site, 'UVM_BURST_WRITE')
        self.inspect(grouped.replace('UVM_WRITE: return 1;', 'UVM_BURST_WRITE, UVM_WRITE: return 1;')
                     .replace('UVM_BURST_WRITE: return 3;', ''))

    def test_both_kinds_in_one_condition(self):
        single = 'op.kind == UVM_BURST_WRITE'
        for expr in ('op.kind == UVM_WRITE || op.kind == UVM_BURST_WRITE',
                     'UVM_BURST_WRITE == op.kind || op.n_bits > 8 || UVM_WRITE == op.kind',
                     'op.kind != UVM_WRITE && op.kind != UVM_BURST_WRITE'):
            with self.subTest(expr=expr):
                self.inspect(DIRECTION.replace(single, expr))
        for expr in ('op.kind == UVM_READ || op.kind == UVM_BURST_WRITE',
                     'op.kind == UVM_WRITE || op.kind != UVM_BURST_WRITE',
                     'op.kind == UVM_WRITE && op.kind != UVM_BURST_WRITE',
                     'op.kind == UVM_WRITE || (op.n_bits > 8 && op.kind == UVM_BURST_WRITE)'):
            with self.subTest(expr=expr):
                (site, _), = self.inspect(DIRECTION.replace(single, expr), KIND)
                self.assertEqual(site, 'UVM_BURST_WRITE')
        other = DIRECTION.replace('(bus_op_t op)', '(bus_op_t op, bus_op_t last)')
        self.inspect(other.replace(single, 'last.kind == UVM_WRITE || ' + single), KIND)

    def test_other_symbols(self):
        for src in (FRONT, BUS, DIRECTION, CASE):
            self.inspect(src.replace('uvm_pkg', 'local_pkg'))
        for src in (BUS, DIRECTION, CASE):
            for type_name in ('uvm_reg_item', 'other_op'):
                self.inspect(src.replace('bus_op_t op', type_name + ' op'))
        self.inspect(DIRECTION.replace('uvm_access_e', 'other_kind_e'))
        for expr in ('op.kind == UVM_WRITE', 'op.kind inside {UVM_WRITE, UVM_BURST_WRITE}'):
            self.inspect(DIRECTION.replace('op.kind == UVM_BURST_WRITE', expr))


if __name__ == '__main__':
    unittest.main()
