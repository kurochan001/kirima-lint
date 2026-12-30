# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest
from harness import CASES, WITH_TIDY, CliTestCase, ids


class TestbenchTest(CliTestCase):
    def inspect(self, src, expected=(), *args, status=None):
        code = int(bool(expected)) if status is None else status
        r = self.check(code, '--profile', 'tb', *args, self.write(src))
        self.assertEqual(ids(r), list(expected), r)
        return r['findings']

    def test_guarded_values(self):
        s = (CASES / 'compare.sv').read_text()
        for guard in ['if (!$isunknown({got, exp}))',
                      'if (!$isunknown(got) && !$isunknown(exp))',
                      'if ($isunknown(got) || $isunknown(exp)) return; else']:
            with self.subTest(guard=guard):
                self.inspect(s.replace('if (got', guard + ' if (got'))
        for guard in ['if (!$isunknown(exp))', 'if (!$isunknown({got[0], exp}))',
                      'if ($isunknown({got, exp}))']:
            self.inspect(s.replace('if (got', guard + ' if (got'), ['KL-TB-001'])
        self.inspect(s.replace('if (got', 'if (!$isunknown({got, exp})) begin got = 8\'hx; if (got')
                     .replace('endtask', 'end endtask'), ['KL-TB-001'])
        self.inspect(s.replace('$error', '$display'))
        self.inspect(s.replace('$error("mismatch");', 'begin $fatal(1); end'), ['KL-TB-001'])

    def test_calls_in_assert_condition(self):
        src = 'module tb; bit [7:0] v; initial assert(std::randomize(v)); endmodule'
        f, = self.inspect(src, ['KL-RAND-001'])
        self.assertEqual(f['confidence'], 'medium')
        self.inspect('''module m; class c; rand bit v; endclass c o;
        initial begin o = new(); assert(o != null) if (!o.randomize()) $fatal(1); end
        endmodule''')

    def test_shadow_limits(self):
        s = (CASES / 'shadow.sv').read_text()
        self.inspect(s.replace("automatic bit [7:0] addr = 8'h42;", ""),
                     ['slang/tautological-self-compare'])
        self.inspect(s.replace('addr == addr', 'addr[0] == addr[1]'),
                     ['slang/randomize-var-shadow'] * 2)
        self.inspect(s.replace('addr == addr', 'this.addr == local::addr'))
        self.inspect(s.replace('addr == addr', 'addr == local::addr'),
                     ['slang/randomize-var-shadow'])
        self.inspect(s.replace('addr == addr', 'addr == addr; addr == addr'),
                     ['KL-RAND-002', 'KL-RAND-002'])

    def test_result_discard(self):
        s = 'module m; class c; rand bit v; endclass c o; initial begin o=new(); o.randomize(); end endmodule'
        self.inspect(s, ['slang/unused-result'])
        cast = s.replace('o.randomize()', "void'(o.randomize())")
        self.inspect(cast)
        if WITH_TIDY:
            self.inspect(cast, ['slang-tidy/NoVoidCastOfRandomize'], '--tidy',
                         'NoVoidCastOfRandomize', status=0)
        wrapped = s.replace('initial', '''function automatic void verify(input int code);
        if(code==0) $fatal(1); endfunction initial''').replace('o.randomize()', 'verify(o.randomize())')
        self.inspect(wrapped)

    def test_child_capture(self):
        s = 'module m; initial for(int i=0; i<5; i++) fork $display(i); join_none endmodule'
        self.inspect(s, ['slang/fork-loop-var'])
        self.inspect(s.replace('join_none', '$display(1); join_any'), ['slang/fork-loop-var'])
        self.inspect(s.replace('$display(i);', '$display(1);'))
        self.inspect(s.replace('fork $display(i); join_none',
                               'begin automatic int j=i; fork $display(j); join_none end'))
        self.inspect(s.replace('join_none', 'join'))


if __name__ == '__main__':
    unittest.main()
