# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Find covergroups that no event and no call in the analyzed sources samples."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-COV-011'


class RuntimeSamplingTest(CliTestCase):
    def inspect(self, source, *names, extra=()):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path, *extra)), [])
        result = self.check(0, '--profile', 'tb', '--check', RULE, path, *extra)
        self.assertEqual(ids(result), [RULE] * len(names))
        for f, name in zip(result['findings'], names):
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['evidence'], dict(covergroup=name))
            self.assertEqual(span(source.encode(), f['location']), name)
            self.assertEqual(len(f['relatedLocations']), 1)

    def module(self, header, body='', *names):
        self.inspect(f"""module demo(input logic clk, input logic [1:0] mode);
  covergroup cg{header}; coverpoint mode; endgroup
  cg c = new();
  {body}
endmodule
""", *names)

    def test_module_covergroup(self):
        self.module('', '', 'cg')
        self.module(' @(posedge clk)')
        self.module('', 'always @(posedge clk) c.sample();')
        self.module('', 'initial c.stop();', 'cg')

    def test_embedded_covergroup(self):
        source = """module demo;
  class cov;
    bit [1:0] mode;
    covergroup cg; coverpoint mode; endgroup
    function new(); cg = new(); endfunction
    function void write(bit [1:0] m); mode = m; CALL endfunction
  endclass
  initial begin automatic cov c = new(); c.write(1); end
endmodule
"""
        self.inspect(source.replace('CALL', ''), 'cg')
        self.inspect(source.replace('CALL', 'cg.sample();'))
        self.inspect(source.replace('CALL', '').replace('c.write(1);', 'c.cg.sample();'))
        self.inspect(source.replace('CALL', '').replace('cg = new();', ''))

    def test_sample_arguments(self):
        source = """module demo;
  covergroup cg with function sample(int v); coverpoint v; endgroup
  cg c = new();
  initial $display("%f", c.get_inst_coverage());
endmodule
"""
        self.inspect(source, 'cg')
        self.inspect(source.replace('$display', 'c.sample(1); initial $display'))

    def test_generic_class_and_other_file(self):
        source = """package p;
  class cov #(int W = 2);
    bit [W-1:0] mode;
    covergroup cg; coverpoint mode; endgroup
    function new(); cg = new(); endfunction
  endclass
endpackage
module demo;
  p::cov #(2) a = new();
  p::cov #(3) b = new();
endmodule
"""
        self.inspect(source, 'cg')
        other = self.write('module sampler; initial $root.demo.a.cg.sample(); endmodule', 'other.sv')
        self.inspect(source, extra=(other,))

    def test_derived_covergroup(self):
        source = """module demo;
  class base;
    bit [1:0] mode;
    covergroup cg; coverpoint mode; endgroup
    function new(); cg = new(); endfunction
  endclass
  class derived extends base;
    covergroup extends cg; coverpoint mode[0]; endgroup
    function new(); super.new(); cg = new(); endfunction
    function void take(); CALL endfunction
  endclass
  derived d = new();
  initial d.take();
endmodule
"""
        self.inspect(source.replace('CALL', 'cg.sample();'))


if __name__ == '__main__':
    unittest.main()
