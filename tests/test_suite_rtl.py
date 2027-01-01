# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Reads before a later write in one block, and parameters that hold a fill literal."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

STALE = 'KL-RTL-066'
FILL = 'KL-RTL-067'


class StaleReadTest(SemanticsCase):
    profile = 'rtl'

    def block(self, body, count=0, head='always_comb', decl=''):
        return self.lint(f'''module m(input logic [3:0] a, b, input logic en, input logic [1:0] i,
         output logic [3:0] y, z);
  typedef struct packed {{ logic [3:0] lo, hi; }} pair_t;
  logic [3:0] t;
  pair_t p;
  {decl}
  {head} begin {body} end
endmodule''', STALE, count)

    def test_read_before_later_write(self):
        for head, name in (('always_comb', 'always_comb'), ('always_latch', 'always_latch'),
                           ('always @*', 'always @*'), ('always @(*)', 'always @*')):
            with self.subTest(head=head):
                source, (item,) = self.block('y = t; t = a + 4\'d1;', 1, head)
                self.assertEqual(item['evidence'], {'variable': 't', 'process': name})
                self.assertEqual(span(source, item['location']), 't')
                self.assertEqual([r.split(' ')[0] for r in self.related(source, item)], ['t', 't;'])

    def test_conditions_branches_and_parts(self):
        for body in ('if (t == 0) y = a; else y = b; t = a;',
                     'case (t) 4\'d0: y = a; default: y = b; endcase t = a;',
                     'y = a; if (en) y = t; t = a;',
                     'y = p.lo; p.lo = a; p.hi = b;',
                     'y = {3\'b0, t[0]}; t[0] = a[0]; t[3:1] = b[3:1];',
                     'y = t; if (en) t = a; else t = b;',
                     'for (int k = 0; k < 4; k++) begin y[k] = t[0]; t[0] = a[k]; end'):
            with self.subTest(body=body):
                self.block(body, 1)

    def test_written_first_or_other_part(self):
        for body in ('t = a + 4\'d1; y = t;', 'y = a; z = b;',
                     't = a; if (en) t = b; y = t;',
                     'p.lo = a; y = p.lo; p.hi = b;',
                     'y = p.lo; p.hi = b;',
                     'y = {3\'b0, t[0]}; t[3:1] = b[3:1];',
                     'if (en) y = t; else begin y = a; t = b; end'):
            with self.subTest(body=body):
                self.block(body)

    def test_own_target_index_and_subroutine(self):
        # KL-RTL-005 covers the first form. The index and the function leave the order open.
        self.block('t = t + a; y = t;')
        self.block('y = mem[i]; mem[i] = a;', decl='logic [3:0] mem [4];')
        self.block('set(); y = t; t = b;',
                   decl='function automatic void set(); t = a; endfunction')

    def test_clocked_or_timed_block(self):
        self.block('y <= t; t <= a;', head='always_ff @(posedge en)')
        self.block('y = t; #1 t = a;', head='always @*')


class FillParameterTest(SemanticsCase):
    profile = 'rtl'

    def param(self, decl, use='assign y = P;', count=0):
        return self.lint(f'''module m(input logic [7:0] d, output logic [7:0] y, output logic z);
  {decl}
  {use}
endmodule''', FILL, count)

    def test_untyped_fill(self):
        for keyword in ('localparam', 'parameter'):
            for bit in '1xz':
                with self.subTest(keyword=keyword, bit=bit):
                    source, (item,) = self.param(f"{keyword} P = '{bit};", count=1)
                    self.assertEqual(item['evidence'], {
                        'parameter': 'P', 'literal': f"'{bit}", 'parameterWidth': 1,
                        'targetWidth': 8})
                    self.assertEqual(span(source, item['location']), 'P')

    def test_expression_context(self):
        self.param("localparam P = '1;", 'assign y = d & P;', 1)
        self.param("localparam P = '1;", 'assign z = d == P;', 1)

    def test_typed_zero_or_one_bit(self):
        for decl, use in (("localparam logic [7:0] P = '1;", 'assign y = P;'),
                          ("localparam [7:0] P = '1;", 'assign y = P;'),
                          ("localparam P = '0;", 'assign y = P;'),
                          ("localparam P = 8'hff;", 'assign y = P;'),
                          ("localparam P = '1;", 'assign z = P;'),
                          ("localparam P = '1;", 'assign y = {8{P}};'),
                          ('', "assign y = '1;")):
            with self.subTest(decl=decl, use=use):
                self.param(decl, use)


if __name__ == '__main__':
    unittest.main()
