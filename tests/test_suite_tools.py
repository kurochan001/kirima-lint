# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Forms that Icarus Verilog 13.0 or Verilator 5.052 and 5.054 evaluate differently."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

ICARUS_RTL = 'KL-RTL-068'
VERILATOR_RTL = 'KL-RTL-069'
ICARUS_TB = 'KL-TB-050'
VERILATOR_TB = 'KL-TB-051'


class FormCase(SemanticsCase):
    rule = tool = versions = None

    def form(self, source, form, *texts):
        raw, found = self.lint(source, self.rule, len(texts))
        for item in found:
            self.assertEqual(item['evidence'],
                             {'form': form, 'tool': self.tool, 'versions': self.versions})
        self.assertEqual([span(raw, item['location']) for item in found], list(texts))

    def clean(self, *sources):
        for source in sources:
            with self.subTest(source=source):
                self.lint(source, self.rule)


class IcarusRtlTest(FormCase):
    profile = 'rtl'
    rule, tool, versions = ICARUS_RTL, 'Icarus Verilog', '13.0'

    def element(self, body):
        return f'''module m(input logic clk, input logic [1:0] i);
  typedef struct packed {{ logic signed [7:0] s; logic [7:0] u; }} pair_t;
  logic signed [7:0] mem [4], v; logic [7:0] raw [4]; pair_t p;
  always_comb begin mem = '{{default: 0}}; raw = '{{default: 0}}; p = '0; v = 0; {body} end
endmodule'''

    def test_signed_element_update(self):
        for text in ('mem[1] >>>= 1', 'mem[i] /= 2', 'mem[i] %= 3', 'p.s >>>= 1'):
            with self.subTest(text=text):
                self.form(self.element(text + ';'), 'signedElementUpdate', text)

    def test_class_property_update(self):
        self.form('''module m;
  class C; int level; function void halve(); this.level /= 2; endfunction endclass
endmodule''', 'signedElementUpdate', 'this.level /= 2')

    def test_other_updates(self):
        self.clean(*(self.element(text + ';') for text in
                     ('mem[1] = mem[1] >>> 1', 'mem[1] += 1', 'mem[1] *= 2', 'mem[1] <<<= 1',
                      'mem[1] >>= 1', 'raw[1] /= 2', 'p.u >>>= 1', 'v >>>= 1')))

    def test_typedef_dimensions(self):
        self.form('module m; typedef logic [7:0] row_t [0:3]; row_t table2 [0:1]; endmodule',
                  'typedefDimensions', 'table2')
        self.clean('module m; typedef logic [7:0] row_t [0:3]; row_t a [0:3]; row_t b; endmodule',
                   'module m; logic [7:0] a [0:1][0:3]; endmodule',
                   'module m; typedef logic [7:0] byte_t; byte_t a [0:1]; endmodule')


class IcarusTbTest(FormCase):
    rule, tool, versions = ICARUS_TB, 'Icarus Verilog', '13.0'

    def classes(self, body, extra=''):
        return f'''module m;
  class B;
    virtual function int id(); return 1; endfunction
    function int call(); {extra} endfunction
  endclass
  class D extends B;
    virtual function int id(); return 2; endfunction
  endclass
  function automatic void use_it(B b); {body} endfunction
endmodule'''

    def test_virtual_call(self):
        self.form(self.classes('$display(b.id());'), 'virtualCall', 'b.id()')
        self.form(self.classes('', 'return id();'), 'virtualCall', 'id()')
        self.form('''module m;
  class B; virtual function int id(); return 1; endfunction endclass
  class D extends B; virtual function int id(); return super.id() + 1; endfunction endclass
  initial begin
    automatic D d = new; automatic B b = d;
    $display(d.id(), b.id());
  end
endmodule''', 'virtualCall', 'b.id()')

    def test_exact_object_or_no_override(self):
        self.clean('''module m;
  class B; virtual function int id(); return 1; endfunction endclass
  class D extends B; virtual function int id(); return 2; endfunction endclass
  B b;
  initial begin b = new; $display(b.id()); end
endmodule''', '''module m;
  class B; virtual function int id(); return 1; endfunction endclass
  class D extends B; int n; endclass
  function automatic void use_it(B b); $display(b.id()); endfunction
endmodule''', '''module m;
  class B; function int id(); return 1; endfunction endclass
  class D extends B; function int id(); return 2; endfunction endclass
  function automatic void use_it(B b); $display(b.id()); endfunction
endmodule''')

    def test_uvm_is_out_of_reach(self):
        self.clean('package uvm_pkg; endpackage ' + self.classes('$display(b.id());'))

    def test_queue(self):
        def queue(body):
            return f'module m; int q[$], r[$], d[], f[4]; int n; initial begin {body} end endmodule'
        self.form(queue('r = q[1:2];'), 'queueSlice', 'q[1:2]')
        self.form(queue('r = q[1:$];'), 'queueSlice', 'q[1:$]')
        self.clean(queue('r = q;'), queue('n = q[$];'), queue('n = f[1:2] == f[2:3];'))
        for text in ('q.size() == 0', 'q.size() != 4', 'q.size() < 3', 'q.size() <= n', '3 > q.size()'):
            with self.subTest(text=text):
                self.form(queue(f'wait ({text}); n = 1;'), 'queueSizeWait', text)
        # A push wakes these. The last one reads the size again after a delay.
        self.clean(*(queue(body) for body in
                     ('wait (q.size() != 0); n = 1;', 'wait (q.size() > 2); n = 1;',
                      'wait (q.size() == 2); n = 1;', 'wait (d.size() == 0); n = 1;',
                      'while (q.size() != 0) #1 n++;')))

    def test_disable_fork_in_task(self):
        def task(body, start='fork #5 n = 1; join_none stop_all();'):
            return f'''module m; int n;
  task stop_all(); {body} endtask
  initial begin {start} end
endmodule'''
        self.form(task('disable fork;'), 'disableForkInTask', 'disable fork;')
        self.clean(task('fork #5 n = 2; join_none disable fork;'),
                   task('n = 3;', 'fork #5 n = 1; join_none disable fork;'))

    def test_string_order(self):
        def compare(text):
            return (f'module m; string s = "b", k = "a"; '
                    f'initial if ({text}) $display("x"); endmodule')
        for text in ('s < "a"', 's <= "a"', '"a" > s', '"a" >= s'):
            with self.subTest(text=text):
                self.form(compare(text), 'stringLiteralOrder', text)
        self.clean(*(compare(text) for text in ('s > "a"', 's >= "a"', 's == "a"', 's < k',
                                                '"a" < s', 's.compare("a") < 0')))


class VerilatorRtlTest(FormCase):
    profile = 'rtl'
    rule, tool, versions = VERILATOR_RTL, 'Verilator', '5.052, 5.054'

    def test_large_decimal(self):
        for text in ('2147483648', '3000000000', '5000000000'):
            with self.subTest(text=text):
                self.form(f'module m(output logic [63:0] y); assign y = {text}; endmodule',
                          'largeDecimal', text)
        self.form('module m; localparam longint LIMIT = 3000000000; endmodule',
                  'largeDecimal', '3000000000')

    def test_sized_or_small_number(self):
        for text in ("64'd3000000000", '2147483647', "'hB2D05E00"):
            with self.subTest(text=text):
                self.form(f'module m(output logic [63:0] y); assign y = {text}; endmodule', '')
        self.clean('module m(output logic [31:0] y); assign y = 3000000000; endmodule')

    def test_partial_slice(self):
        def unpack(size, width):
            return f'''module m(input logic [{width - 1}:0] p, output logic [{width - 1}:0] y);
  always_comb {{<<{size}{{y}}}} = p;
endmodule'''
        self.form(unpack(3, 8), 'partialSliceUnpack', '{<<3{y}}')
        self.clean(unpack(4, 8), unpack(1, 7),
                   '''module m(input logic [7:0] p, output logic [7:0] y);
  assign y = {<<3{p}};
endmodule''', '''module m(input logic [7:0] p, output logic [7:0] y);
  always_comb {>>{y}} = p;
endmodule''')


class VerilatorTbTest(FormCase):
    rule, tool, versions = VERILATOR_TB, 'Verilator', '5.052, 5.054'

    def test_real_target(self):
        self.form('module m; real r; initial r = 3000000000; endmodule',
                  'largeDecimal', '3000000000')
        self.clean('module m; real r; initial r = 3000000000.0; endmodule')

    def test_covergroup_stop(self):
        def group(body):
            return f'''module m; bit v;
  covergroup cg; coverpoint v; endgroup
  cg c = new;
  initial begin c.sample(); {body} c.sample(); end
endmodule'''
        self.form(group('c.stop();'), 'covergroupStop', 'c.stop()')
        self.clean(group('c.start();'))

    def test_final_after_fatal(self):
        report = 'final $display("summary");'
        self.form(f'module m; initial #5 $fatal(1, "x"); {report} endmodule',
                  'finalAfterFatal', 'final')
        self.clean(f'module m; initial #5 $finish; {report} endmodule',
                   'module m; initial #5 $fatal(1, "x"); endmodule')


if __name__ == '__main__':
    unittest.main()
