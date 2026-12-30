# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Advisory checks must be explicitly enabled and preserve the normal gate."""
import unittest
from harness import WITH_TIDY, CliTestCase, ids


class OptionalTest(CliTestCase):
    def inspect(self, check, source, expected=True):
        profile = 'tb' if check.startswith('KL-TB-') else 'rtl'
        args = (self.write(source), '--profile', profile)
        self.assertEqual(ids(self.check(0, *args)), [])
        report = self.check(0, *args, '--check', check, '--check', check)
        self.assertEqual(ids(report), [check] if expected else [], report)
        self.assertEqual(report['configuration']['optionalChecks'], [check])
        if expected:
            item, = report['findings']
            self.assertEqual(item['severity'], 'advice')
            self.assertTrue(item['evidence'])
            self.assertTrue(item['relatedLocations'])
            return item

    def test_selection(self):
        src = self.write('module top; endmodule')
        self.check(2, '--check', 'KL-RTL-001', src)
        self.check(2, '--check', 'MissingCheck', src)
        self.check(2, '--check', 'KL-RTL-005', '--profile', 'tb', src)

    def test_initialized_drivers(self):
        for process in ['always_ff @(posedge clk) q<=x;', 'always_comb q=x;',
                        'always_latch if(clk) q=x;']:
            with self.subTest(process=process):
                s = f'module m(input logic clk,x,output logic q=0); {process} endmodule'
                self.inspect('KL-RTL-004', s)
                self.inspect('KL-RTL-004', s.replace('q=0', 'q'), False)
                self.inspect('KL-RTL-004', s.replace('output logic q=0);',
                                                     'output logic y); logic q=0; assign y=q;'))
        s = self.write('module d(input logic x,output logic q=0); assign q=x; endmodule')
        self.assertEqual(ids(self.check(1, '--check', 'KL-RTL-004', s)), ['slang/mixed-var-assigns'])

    def test_read_before_write(self):
        s = 'module d(input logic x,output logic q); always_comb q=q^x; endmodule'
        f = self.inspect('KL-RTL-005', s)
        self.assertEqual(f['location']['column'], s.index('q^x') + 1)
        self.inspect('KL-RTL-005', s.replace('q=q^x;', 'begin q=0; q=q^x; end'), False)
        self.inspect('KL-RTL-005', s.replace('q=q^x;', 'q=x;'), False)
        self.inspect('KL-RTL-005', s.replace('always_comb', 'always @(posedge x)'), False)

    def test_selector(self):
        s = 'module d(input logic s,a,b,output logic q); always_comb if(s) q=a; else q=b; endmodule'
        f = self.inspect('KL-RTL-006', s)
        self.assertEqual(f['evidence']['selector'], 's')
        self.assertEqual(f['evidence']['example']['mergedBit'], "1'bx")
        self.inspect('KL-RTL-006', s.replace('input logic s', 'input bit s'), False)
        self.inspect('KL-RTL-006', s.replace('q=b', 'q=a'), False)
        self.inspect('KL-RTL-006', s.replace('if(s) q=a; else q=b;', 'q=s?a:b;'), False)

    def test_input_port_kind(self):
        s = 'module m(input logic a,b, input wire c, input var logic d, inout wire e); endmodule'
        f = self.inspect('KL-RTL-007', s)
        self.assertEqual(f['evidence']['port'], 'a')
        self.assertEqual(f['evidence']['effectiveKind'], 'net')
        self.inspect('KL-RTL-007', s.replace('input logic', 'input wire logic'), False)
        self.inspect('KL-RTL-007', s.replace('input logic', 'input var logic'), False)
        self.inspect('KL-RTL-007', 'module m(a); input wire a; endmodule', False)

    def test_packed_range_order(self):
        s = 'module m(input logic [0:7] a,output logic [7:0] b); assign b=a; endmodule'
        f = self.inspect('KL-RTL-008', s)
        self.assertEqual(f['evidence']['sourceRange'], [0, 7])
        self.assertEqual(f['evidence']['targetRange'], [7, 0])
        self.inspect('KL-RTL-008', s.replace('[7:0]', '[0:7]'), False)
        self.inspect('KL-RTL-008', s.replace('[0:7]', '[7:0]'), False)
        self.inspect('KL-RTL-008', s.replace('b=a;', 'b=a[0:7];'), False)

    def test_struct_layout(self):
        s = ('typedef struct packed { logic [2:0] a; logic [4:0] b; } t; '
             'module m(input logic [3:0] x,y, output t z); assign z={x,y}; endmodule')
        f = self.inspect('KL-RTL-009', s)
        self.assertEqual(f['evidence']['parts'],
                         [dict(field='a', fieldWidth=3, operandWidth=4),
                          dict(field='b', fieldWidth=5, operandWidth=4)])
        correct = s.replace('[3:0] x,y', '[2:0] x, input logic [4:0] y')
        self.inspect('KL-RTL-009', correct, False)
        self.inspect('KL-RTL-009', correct.replace('{x,y}', "'{a:x,b:y}"), False)
        self.inspect('KL-RTL-009', s.replace('output t', 'output logic [7:0]'), False)

    def test_unsized_stream(self):
        s = 'module d(input logic x,output logic [32:0] q); assign q={>>{x,1}}; endmodule'
        f = self.inspect('KL-RTL-010', s)
        self.assertEqual(f['evidence']['literalWidth'], 32)
        self.inspect('KL-RTL-010', s.replace('x,1', "x,32'd1"), False)
        self.inspect('KL-RTL-010', s.replace('32:0', '1:0').replace('x,1', "x,'0"), False)
        ordinary = self.write(s.replace('{>>{x,1}}', '{x,1}'))
        self.assertEqual(ids(self.check(1, '--check', 'KL-RTL-010', ordinary)),
                         ['slang/unsized-concat'])

    @unittest.skipUnless(WITH_TIDY, 'requires slang-tidy')
    def test_ff_temporary(self):
        s = 'module d(input logic clk,x,output logic q); always_ff @(posedge clk) q=x; endmodule'
        for body, expected in [('q=x;', ['slang-tidy/AlwaysFFBlocking']), ('q<=x;', []),
                               ('begin logic temp; temp=~x; q<=temp; end', [])]:
            path = self.write(s.replace('q=x;', body))
            self.assertEqual(ids(self.check(0, '--tidy', 'AlwaysFFBlocking', path)), expected)


if __name__ == '__main__':
    unittest.main()
