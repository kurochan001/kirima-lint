# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest
from harness import CASES, WITH_TIDY, CliTestCase, ids


class TestbenchTest(CliTestCase):
    def inspect(self, src, expected=(), *args, status=None):
        code = int(bool(expected)) if status is None else status
        r = self.check(code, '--profile', 'tb', *args, self.write(src))
        self.assertEqual(ids(r), list(expected), r)
        return r['findings']

    def test_comparison_example(self):
        src = 'module m(input bit [3:0] a, input logic [3:0] b); initial if(a != b)$error; endmodule'
        f, = self.inspect(src, ['KL-TB-001'])
        self.assertEqual(f['evidence']['example'], dict(lhs='a', rhs='b', leftValue="4'b0000",
                                                       rightValue="4'b000x", result="1'bx"))
        f, = self.inspect(src.replace('a != b', "4'hf != b"), ['KL-TB-001'])
        self.assertNotIn('example', f['evidence'])
        src = (CASES / 'compare.sv').read_text().replace('if (got', 'if (!$isunknown(got)) if (got')
        f, = self.inspect(src, ['KL-TB-001'])
        self.assertEqual(f['evidence']['example']['rightValue'], "8'b0000000x")

    def test_binary_display(self):
        src = ('module m; int a[int]; initial $display("%m %% %d %b",1,a.exists(1), '
               '"%0b", a.exists(2)); endmodule')
        f, = self.inspect(src, ['KL-TB-002'], status=0)
        self.assertEqual(f['relatedLocations'][0]['column'], src.index('%b') + 1)
        self.assertEqual(f['evidence']['defaultWidth'], 32)
        self.assertEqual(f['severity'], 'advice')
        self.assertIn('%0b', f['message'])
        self.inspect(src.replace('%b', '%32b'))
        self.inspect(src.replace('a.exists(1)', "bit'(a.exists(1))"))
        self.inspect(src.replace('a.exists(1)', '1'))
        self.inspect('''module m; class obj;
          function int exists(int n); return n; endfunction
          endclass obj c; initial $display("%b", c.exists(4)); endmodule''')
        self.inspect('module m; int a[int]; initial $display("%b %b", a.exists(1)); endmodule',
                     ['slang/format-no-arg'])

    def test_string_display(self):
        src = 'module m(input bit sel); initial $write("%s",sel ? "YES" : "NO"); endmodule'
        f, = self.inspect(src, ['KL-TB-003'], '--lang', 'ja', status=0)
        self.assertEqual(f['location']['column'], src.index('?') + 1)
        self.assertEqual(f['evidence'], dict(format='%s', leftBytes=3, rightBytes=2, packedWidth=24))
        self.assertIn('余白', f['message'])
        self.inspect(src.replace('YES', 'OK'))
        self.inspect(src.replace('sel ?', '1 ?'))
        self.inspect(src.replace('%s', '%0s'))
        self.inspect(src.replace('"YES"', """string'("YES")"""))
        self.inspect(src.replace('%s', '%b'))

    def test_mixed_format_args(self):
        src = (r'module m(input bit sel); int a[int]; string s; '
               r'initial s = $sformatf("\\n%m %% %s %b",sel ? "YES" : "NO", a.exists(1)); endmodule')
        findings = self.inspect(src, ['KL-TB-003', 'KL-TB-002'], status=0)
        for f, spec in zip(findings, ['%s', '%b']):
            self.assertEqual(f['relatedLocations'][0]['column'], src.index(spec) + 1)
        self.assertTrue(self.check(0, '--profile', 'rtl', 'input.sv')['clean'])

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

    def test_guard_side_effects(self):
        src = (CASES / 'guard_write.sv').read_text()
        for effect in ('change(got)', "(got = 1'bx) === 1'bx"):
            with self.subTest(effect=effect):
                self.inspect(src.replace('change(got)', effect), ['KL-TB-001'])
        early = src.replace('!$isunknown({got,exp}) && change(got)',
                            '$isunknown({got,exp}) || !change(got)')
        self.inspect(early.replace(')\n      if (got', ') $display; else\n      if (got'),
                     ['KL-TB-001'])
        self.inspect(src.replace('change(got)', '(got || exp)'))
        self.inspect(src.replace('change(got)', 'got[0]').replace('logic got, exp;',
                                                              'logic [1:0] got, exp;'))

    def test_immediate_return_guard(self):
        sample = (CASES / 'compare.sv').read_text()

        def with_guard(guard):
            return sample.replace('if (got', guard + '\n    if (got')

        for guard in ['if ($isunknown({got, exp})) return;',
                      'if ($isunknown(got) || $isunknown(exp)) begin return; end',
                      'if ($isunknown({got, exp}) || got[0]) return;']:
            with self.subTest(guard=guard):
                self.inspect(with_guard(guard))
        for guard in ['if (!$isunknown({got, exp})) return;',
                      'if ($isunknown(got) && $isunknown(exp)) return;',
                      'if ($isunknown({got[0], exp})) return;',
                      'if ($isunknown({got, exp})) $display("unknown");',
                      "if ($isunknown({got, exp})) return; got = 8'hxx;",
                      'if ($isunknown({got, exp})) return; #1',
                      'if ($isunknown({got, exp})) return; if (got[0])']:
            with self.subTest(guard=guard):
                self.inspect(with_guard(guard), ['KL-TB-001'])
        f, = self.inspect(with_guard('if ($isunknown(got)) return;'), ['KL-TB-001'])
        self.assertEqual(f['evidence']['example']['rightValue'], "8'b0000000x")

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
