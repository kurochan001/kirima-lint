# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Sampling points, vector edge functions and repeated formal assumptions."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

CURRENT, EDGE, REPEAT = 'KL-SVA-013', 'KL-SVA-014', 'KL-SVA-016'


def module(text, name='demo'):
    return f"""module {name}(input logic clk, rst_n, fire, input logic [0:3] data,
             input logic [7:4] tag);
{text}
endmodule
"""


class SeriesSvaTest(CliTestCase):
    def inspect(self, rule, text, expected=None):
        path = self.write(text)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(result), [rule] if expected else [])
        if expected:
            f, = result['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(text.encode(), f['location']), expected)
            self.assertEqual(len(f['relatedLocations']), 1)
            return f['evidence']

    def test_const_cast_compared_to_sample(self):
        for condition, sampled in [("const'(tag) == tag", 'tag'),
                                   ("data < const'(tag)", 'data'),
                                   ("fire |=> const'(tag) !== data", 'data')]:
            with self.subTest(condition=condition):
                text = module(f'assert property (@(posedge clk) disable iff (!rst_n) {condition});')
                self.assertEqual(self.inspect(CURRENT, text, "const'(tag)"),
                                 dict(context='comparison', currentSignal='tag',
                                      sampledSignal=sampled))

    def test_const_cast_in_sampled_functions(self):
        for function in ['$sampled', '$past']:
            with self.subTest(function=function):
                text = module(f"assert property (@(posedge clk) {function}(const'(tag)) == data);")
                self.assertEqual(self.inspect(CURRENT, text, "const'(tag)"),
                                 dict(context=function, currentSignal='tag'))

    def test_const_cast_boundaries(self):
        for check in ("const'(tag) == const'(data)", "const'(tag) == 0", "unsigned'(tag) == data",
                      "disable iff (const'(tag) == data) fire", "$sampled(tag) == data"):
            with self.subTest(check=check):
                self.inspect(CURRENT, module(f'assert property (@(posedge clk) {check});'))
        self.inspect(CURRENT, module("always @(posedge clk) assert (const'(tag) == data);"))
        self.inspect(CURRENT, module("always @(posedge clk) assert property (const'(tag) == data);"))

    def test_vector_edge_direction_and_explicit_clock(self):
        for call, name, index in [('$rose', 'data', 3), ('$fell', 'tag', 4)]:
            with self.subTest(call=call):
                text = module(f'cover property (@(negedge clk) {call}({name}));')
                evidence = self.inspect(EDGE, text, name)
                self.assertEqual(evidence, dict(function=call, signal=name, width=4, lsbIndex=index))
        text = module('always @(posedge clk) if ($rose(data, @(posedge clk))) $display("rise");')
        self.assertEqual(self.inspect(EDGE, text, 'data')['lsbIndex'], 3)

    def test_vector_edge_expressions_and_controls(self):
        text = module('assert property (@(posedge clk) $fell({rst_n, fire}));')
        self.assertEqual(self.inspect(EDGE, text, '{rst_n, fire}'), dict(function='$fell', width=2))
        for arg in ('$rose(data[3])', '$fell(fire)', '$rose(|data)', '$changed(tag)',
                    '$stable(data)', "$rose(4'b1000)", "$fell({2'b01, 2'b11})"):
            with self.subTest(arg=arg):
                self.inspect(EDGE, module(f'assert property (@(posedge clk) {arg});'))

    def test_equivalent_assumption_after_assertion(self):
        target = 'assert property (@(posedge clk) disable iff (!rst_n) data < 3);'
        text = module(target + '\nassume property (@(posedge clk) disable iff (!rst_n) (data<3));')
        self.assertEqual(self.inspect(REPEAT, text, target), dict(clock='posedge clk', disableIff=True))

    def test_matching_implication_report_once(self):
        item = 'property (@(negedge clk) fire |=> rst_n);'
        target = 'assert ' + item
        text = module(f'assume {item}\nassume {item}\n{target}')
        self.assertEqual(self.inspect(REPEAT, text, target), dict(clock='negedge clk', disableIff=False))

    def test_different_clock_disable_expression_and_scope(self):
        base = '@(posedge clk) disable iff (!rst_n) fire |=> tag == 2'
        for part, other in [('posedge', 'negedge'), ('clk', 'fire'), ('!rst_n', 'rst_n'),
                            ('disable iff (!rst_n)', ''), ('|=>', '|->'), ('tag', 'data'),
                            ('== 2', '== 3')]:
            with self.subTest(change=other):
                text = module(f'assume property ({base});\n'
                              f'assert property ({base.replace(part, other)});')
                self.inspect(REPEAT, text)
        self.inspect(REPEAT, module(f'assume property ({base});') +
                     module(f'assert property ({base});', 'other'))
        item = '@(posedge clk) tag == 2'
        self.inspect(REPEAT, module(f'assume property ({item});\ncover property ({item});'))

    def test_do_not_equate_user_function_calls(self):
        self.inspect(REPEAT, module("""function automatic bit read_flag(); return 1; endfunction
assume property (@(posedge clk) read_flag());
assert property (@(posedge clk) read_flag());"""))


if __name__ == '__main__':
    unittest.main()
