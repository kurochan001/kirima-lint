# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Advisory checks must be explicitly enabled and preserve the normal gate."""
import unittest
from harness import CASES, WITH_TIDY, CliTestCase, ids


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

    def test_conditional_write(self):
        src = (CASES / 'conditional.sv').read_text()
        path = self.write(src)
        rule = 'KL-RTL-014'
        self.assertTrue(self.check(0, '--check', 'KL-RTL-005', path)['clean'])
        self.check(2, '--profile', 'tb', '--check', rule, path)
        for lang in ('ja', 'en'):
            report = self.check(0, '--lang', lang, '--check', 'KL-RTL-005', '--check', rule, path)
            f, = report['findings']
            self.assertEqual(f['ruleId'], rule)
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(f['location'], dict(path=path, line=4, column=9, endLine=4, endColumn=10))
            self.assertEqual(f['evidence'], dict(variable='y', selector='en',
                                                selectorValue="1'b0", process='always_comb'))
            self.assertEqual([(p['line'], p['column']) for p in f['relatedLocations']],
                             [(3, 9), (3, 13), (4, 5)])

    def test_conditional_read_into_other_variable(self):
        src = (CASES / 'conditional.sv').read_text()
        src = src.replace('always_comb', 'logic x; always_comb').replace('y = d;', 'x = d;')
        src = src.replace('y ^ mask;', 'x ^ mask; x = mask;')
        self.assertEqual(self.inspect('KL-RTL-014', src)['evidence']['variable'], 'x')
        self.inspect('KL-RTL-014', src.replace('y = x ^ mask;', 'x = mask; y = x ^ mask;'), False)
        self.inspect('KL-RTL-014', src.replace('x ^ mask;', 'en ? x : mask;'), False)
        # A missing assignment keeps the original latch warning.
        r = self.check(1, '--check', 'KL-RTL-014', self.write(src.replace(' x = mask;', '')))
        self.assertEqual(ids(r), ['slang/inferred-latch'])

    def test_conditional_controls(self):
        src = (CASES / 'conditional.sv').read_text()
        wide = src.replace('en, d, mask, output logic y',
                           'en, input logic [3:0] d, mask, output logic [3:0] y')
        self.inspect('KL-RTL-014', wide)
        for body in (src.replace('if (en)', "y = 1'b0; if (en)"),
                     src.replace('y = d;', 'y = d; else y = mask;'),
                     src.replace('if (en)', "if (1'b1)"),
                     src.replace('y ^ mask;', 'mask;'),
                     src.replace('always_comb', 'always @*'),
                     src.replace('y = y ^ mask;', 'if (en) y = y ^ mask; else y = d;'),
                     wide.replace('if (en) y = d;', 'if (en) y[0] = d[0];'),
                     '`define USE y\n' + src.replace('y ^ mask;', '`USE ^ mask;'),
                     src.replace('always_comb', 'function automatic logic get(input logic a); '
                                 'return a; endfunction always_comb').replace('y ^ mask;', 'get(y);')):
            with self.subTest(source=body):
                self.inspect('KL-RTL-014', body, False)

    def test_read_before_write(self):
        s = 'module d(input logic x,output logic q); always_comb q=q^x; endmodule'
        f = self.inspect('KL-RTL-005', s)
        self.assertEqual(f['location']['column'], s.index('q^x') + 1)
        self.inspect('KL-RTL-005', s.replace('q=q^x;', 'begin q=0; q=q^x; end'), False)
        self.inspect('KL-RTL-005', s.replace('q=q^x;', 'q=x;'), False)
        self.inspect('KL-RTL-005', s.replace('always_comb', 'always @(posedge x)'), False)

    def test_type_query_is_not_a_read(self):
        # IEEE 1800-2023 20.6.2 and 20.7
        s = ('module d #(parameter int W=8)(input logic [W-1:0] x, output logic [W-1:0] q); '
             'always_comb q=EXPR; endmodule')
        for expr, found in [("{$bits(q){1'b0}}", False), ("W'($bits(q))", False),
                            ("W'($size(q))", False), ('$unsigned(q)', True),
                            ("q ^ {$bits(q){1'b1}}", True), ('x >> q[0]', True)]:
            with self.subTest(expr=expr):
                self.inspect('KL-RTL-005', s.replace('EXPR', expr), found)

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

    def test_static_task(self):
        s = ('module m; task send(input int x); #1 $display(x); endtask '
             'initial fork send(1); send(2); join endmodule')
        f = self.inspect('KL-TB-004', s)
        self.assertEqual(f['evidence'], dict(task='send', calls=2, lifetime='static'))
        self.inspect('KL-TB-004', s.replace('task send', 'task automatic send'), False)
        self.inspect('KL-TB-004', s.replace('fork', 'begin').replace('join', 'end'), False)
        self.inspect('KL-TB-004', s.replace('input int x', '').replace('$display(x)', '$display')
                     .replace('send(1)', 'send()').replace('send(2)', 'send()'), False)
        self.inspect('KL-TB-004', s.replace('task send', 'class a; task send')
                     .replace('endtask', 'endtask endclass a obj = new;')
                     .replace(' send(1)', ' obj.send(1)').replace(' send(2)', ' obj.send(2)'), False)

    def test_non_virtual_dispatch(self):
        s = '''module m;
        class b; function int value(); return 1; endfunction endclass
        class d extends b; function int value(); return 2; endfunction endclass
        initial begin automatic d obj=new; automatic b p=obj; $display(p.value()); end
        endmodule'''
        f = self.inspect('KL-TB-005', s)
        self.assertEqual(f['evidence'], dict(handleType='b', initializerType='d', method='value'))
        self.assertEqual(len(f['relatedLocations']), 3)
        self.inspect('KL-TB-005', s.replace('class b; function', 'class b; virtual function'), False)
        self.inspect('KL-TB-005', s.replace('b p=obj', 'd p=obj'), False)
        self.inspect('KL-TB-005', s.replace('function int value(); return 2; endfunction', ''), False)

    def test_unassigned_handle(self):
        src = ('module m; class b; int v; function int f(); return 1; endfunction endclass '
               'initial begin automatic b h; $display(h.v); end endmodule')
        for s in [src, src.replace('h.v', 'h.f()')]:
            f = self.inspect('KL-TB-006', s)
            self.assertEqual(f['evidence']['diagnostic'], 'unassigned-variable')
            self.inspect('KL-TB-006', s.replace('b h;', 'b h=new;'), False)
        self.inspect('KL-TB-006', src.replace('$display(h.v);', ''), False)
        self.inspect('KL-TB-006', src.replace('automatic b h;', '').replace('initial', 'b h; initial'),
                     False)

    def test_static_members_need_no_object(self):
        # IEEE 1800-2023 8.9 and 8.10
        src = ('module m; class b; static int n; int v; localparam int P=3; '
               'static function int s(); return n; endfunction endclass '
               'initial begin automatic b h; $display(MEMBER); end endmodule')
        for member, found in [('h.n', False), ('h.s()', False), ('h.P', False), ('h.v', True)]:
            with self.subTest(member=member):
                self.inspect('KL-TB-006', src.replace('MEMBER', member), found)

    def test_wildcard_side(self):
        s = '''module m; logic [3:0] x; initial if(4'b1?01 ==? x) $display("match"); endmodule'''
        for op in ['==?', '!=?']:
            f = self.inspect('KL-TB-007', s.replace('==?', op))
            self.assertEqual(f['evidence']['operator'], op)
            self.assertEqual(f['evidence']['maskSide'], 'right')
        self.inspect('KL-TB-007', s.replace("4'b1?01 ==? x", "x ==? 4'b1?01"), False)
        self.inspect('KL-TB-007', s.replace('1?01', '1101'), False)

    def test_force(self):
        s = 'module d; logic a; endmodule module top; d dut(); initial force dut.a=1; endmodule'
        for prefix in ['', 'top.']:
            f = self.inspect('KL-TB-009', s.replace('dut.a', prefix + 'dut.a'))
            self.assertEqual(f['evidence']['resolvedTarget'], 'top.dut.a')
            self.assertEqual(f['evidence']['modulePrefix'], bool(prefix))
        self.inspect('KL-TB-009', 'module top; logic a; initial force a=1; endmodule', False)
        self.inspect('KL-TB-009', 'module top; logic a; initial force top.a=1; endmodule', False)
        self.inspect('KL-TB-009', s.replace('force ', ''), False)

    def test_comparison_literal_width(self):
        s = "module n(input logic [7:0] a,b, output logic y); assign y= a+b >= 7'd5; endmodule"
        f = self.inspect('KL-RTL-011', s)
        self.assertEqual(f['evidence'], dict(operator='>=', fromWidth=7, toWidth=8, side='right'))
        self.inspect('KL-RTL-011', s.replace("7'd5", "8'd5"), False)
        self.inspect('KL-RTL-011', s.replace("7'd5", "8'(7'd5)"), False)
        self.inspect('KL-RTL-011', s.replace("7'd5", '5'), False)
        self.inspect('KL-RTL-011', s.replace("7'd5", "7'hx"), False)
        multi = s.replace("a+b >= 7'd5", "7'd5 == a || 7'd5 == b")
        args = ('--check', 'KL-RTL-011', self.write(multi))
        a, b = self.check(0, *args)['findings']
        self.assertEqual(a['evidence']['side'], 'left')
        self.assertNotEqual(a['fingerprint'], b['fingerprint'])

    def test_time_order(self):
        self.write('`timescale 1ns/1ps\n', 'a.sv')
        self.write('`timescale 10ns/1ns\n', 'b.sv')
        self.write('b.sv a.sv test.sv\n', 'reverse.f')
        src = ('module t; initial begin #1 $display("one"); #2.3 $display("two"); '
               '#1ns $display("explicit"); #0 $display("zero"); end endmodule\n')
        self.write(src, 'test.sv')
        base = ('--profile', 'tb', '--single-unit', 'a.sv', 'b.sv', 'test.sv')
        args = (*base, '--time-order', 'reverse.f')
        self.assertEqual(ids(self.check(0, *base)), [])
        r = self.check(0, *args)
        self.assertEqual(ids(r), ['KL-TB-008', 'KL-TB-008'])
        self.assertEqual(r['checks']['timeOrder'], 'complete')
        self.assertEqual(r['timingComparison'], dict(primarySites=2, alternateSites=2, matchedSites=2))
        for f, delay in zip(r['findings'], ['1', '2.3']):
            self.assertEqual(f['evidence'], dict(delay=delay, module='t',
                                                primary='10ns / 1ns', alternate='1ns / 1ps'))
            self.assertEqual([p['path'] for p in f['relatedLocations']], ['test.sv', 'b.sv', 'a.sv'])
        self.write(src.replace('module t;', 'module t; timeunit 1ns; timeprecision 1ps;'), 'test.sv')
        self.assertEqual(ids(self.check(0, *args)), [])
        self.write(src, 'test.sv')
        self.write('`timescale 1ns/1ps\n', 'b.sv')
        self.assertEqual(ids(self.check(0, *args)), [])
        for order in ['a.sv b.sv test.sv', 'b.sv test.sv', '-DSKIP b.sv a.sv test.sv']:
            self.write(order, 'reverse.f')
            self.check(2, *args)
        self.check(2, *base, '--check', 'KL-TB-008')

    def test_incomplete_alternate(self):
        self.write('`define HAS_A\n', 'a.sv')
        self.write('`ifndef HAS_A\nmodule broken(\n`endif\nmodule t; endmodule\n', 'b.sv')
        self.write('b.sv a.sv', 'reverse.f')
        base = ('--profile', 'tb', '--single-unit', 'a.sv', 'b.sv')
        self.assertTrue(self.check(0, *base)['clean'])
        r = self.check(2, *base, '--time-order', 'reverse.f')
        self.assertEqual(r['checks']['timeOrder'], 'failed')
        self.assertIn('KL-TIME-ORDER', ids(r))
        self.assertTrue(any(f['evidence'].get('configuration') == 'alternate' for f in r['findings']))

    @unittest.skipUnless(WITH_TIDY, 'requires slang-tidy')
    def test_ff_temporary(self):
        s = 'module d(input logic clk,x,output logic q); always_ff @(posedge clk) q=x; endmodule'
        for body, expected in [('q=x;', ['slang-tidy/AlwaysFFBlocking']), ('q<=x;', []),
                               ('begin logic temp; temp=~x; q<=temp; end', [])]:
            path = self.write(s.replace('q=x;', body))
            self.assertEqual(ids(self.check(0, '--tidy', 'AlwaysFFBlocking', path)), expected)


if __name__ == '__main__':
    unittest.main()
