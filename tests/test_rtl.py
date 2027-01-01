# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Regression and control cases for items 01–09."""
import unittest
from harness import CASES, CliTestCase, ids


class RtlTest(CliTestCase):
    def inspect(self, src, expected=(), status=None, *args):
        code = status if status is not None else int(bool(expected))
        obj = self.check(code, '--profile', 'rtl', *args, self.write(src))
        self.assertEqual(ids(obj), list(expected), obj)
        return obj['findings']

    def test_widths_and_ports(self):
        a = 'module m(input logic [8:0] v, output logic [7:0] q); assign q=v; endmodule'
        f, = self.inspect(a, ['slang/width-trunc'])
        self.assertEqual(f['evidence']['fromWidth'], 9)
        self.assertEqual(f['evidence']['toWidth'], 8)
        self.inspect(a.replace('q=v;', 'q=v[7:0];'))
        self.inspect(a.replace('[8:0]', '[5:0]'), ['slang/width-expand'])
        ports = '''module sink #(parameter int W=3)(input logic [W-1:0] a); endmodule
module dut(input logic [7:0] v); sink #(.W(8)) ok(v); sink narrow(v); endmodule'''
        f, = self.inspect(ports, ['slang/port-width-trunc'])
        self.assertEqual(f['location']['column'], ports.splitlines()[1].index('narrow(v)') + 8)
        self.assertEqual(f['evidence']['fromWidth'], 8)
        self.assertEqual(f['evidence']['toWidth'], 3)
        self.inspect(ports.replace('W=3', 'W=8'))
        self.inspect(ports.replace('W=3', 'W=9'), ['slang/port-width-expand'])

    def test_signedness(self):
        s = '''module m(input logic [7:0] a, input logic signed [7:0] b, output logic y);
assign y = b < a; endmodule'''
        self.inspect(s, ['slang/sign-compare'])
        self.inspect(s.replace('b < a', 'b < $signed(a)'))
        s = (CASES / 'shift.sv').read_text().replace(' signed', '')
        self.inspect(s, ['slang/unsigned-arith-shift'])
        s = s.replace('input logic', 'input logic signed')
        self.inspect(s.replace('sample[7:0]', 'sample[0 +: 8]'), ['KL-RTL-001'])

    def test_implicit_net(self):
        s = 'module m(input wire a, output wire y); assign tmp=a; assign y=tmp; endmodule'
        self.inspect(s, ['slang/implicit-net'])
        self.inspect(s.replace('assign tmp', 'wire tmp; assign tmp'))
        r = self.check(2, self.write('`default_nettype none\n' + s))
        self.assertTrue(all(f['severity'] == 'error' for f in r['findings']))

    def test_output_drivers(self):
        self.inspect('module top(output logic dangling); endmodule', ['slang/undriven-port'])
        s = 'module dut(input logic a, output logic [1:0] q); assign q[0] = a; endmodule'
        f, = self.inspect(s, ['slang/partially-undriven-port'])
        self.assertIn('[1]', f['message'])
        self.inspect(s.replace('endmodule', 'assign q[1]=a; endmodule'))
        self.inspect('''module sub(output wire x); assign x=1; endmodule
module top(output wire x); sub u(x); endmodule''')

    def test_port_kind_and_conflict(self):
        self.inspect('module dut(input var logic a); always_comb a = 1; endmodule',
                     ['slang/InputPortAssign'], 2)
        self.inspect("module dut(input wire a); assign a = 1'b1; endmodule",
                     ['slang/port-coercion'])
        self.inspect('''module dut(input logic clk,d, output logic q);
assign q=d; always @(posedge clk) q <= d; endmodule''', ['slang/mixed-var-assigns'])
        self.inspect('''module dut(input wire a,b, output tri q);
assign q=a?1'b0:1'bz; assign q=b?1'b1:1'bz; endmodule''')

    def test_latch_paths(self):
        s = 'module m(input logic en,d, output logic q); always_comb if (en) q=d; endmodule'
        self.inspect(s, ['slang/inferred-latch'])
        self.inspect(s.replace('if (en) q=d;', 'begin q=0; if (en) q=d; end'))
        self.inspect(s.replace('always_comb', 'always_latch'))
        legacy = s.replace('logic', 'wire').replace('output wire', 'output reg')
        legacy = legacy.replace('always_comb', 'always @(*)')
        self.inspect(legacy, ['KL-RTL-003'], 1, '--std', '1364-2005')
        self.inspect(legacy.replace('q=d;', 'q=d; else q=0;'))
        self.inspect(legacy.replace('if (en) q=d;', 'begin q=0; if (en) q=d; end'))
        self.inspect(legacy.replace('@(*)', '@(posedge d)'))

    def test_latch_in_verilog_loop(self):
        # A static index is not unrolled by slang. Compare with int i, which is.
        s = """module m(input wire en, input wire signed [31:0] n, input wire [7:0] a, b, output reg [7:0] q);
  integer i, j;
  always @(*) LOOP
endmodule"""
        full = 'for (i = 0; i < 8; i = i + 1) q[i] = a[7-i];'
        for body in [full, full.replace('(i =', '(int i ='),
                     'for (i = 7; i >= 0; i = i - 1) q[i] = a[i];',
                     'begin : named integer k; for (k = 0; k < 8; k = k + 1) q[k] = a[k]; end',
                     full.replace('q[i] = a[7-i];', 'if (en) q[i] = a[i]; else q[i] = b[i];'),
                     'for (i = 0; i < 2; i = i + 1) for (j = 0; j < 4; j = j + 1) q[i*4+j] = a[j];',
                     'begin for (i = 0; i < 4; i = i + 1) q[i] = a[i]; q[7:4] = b[7:4]; end']:
            with self.subTest(body=body):
                self.inspect(s.replace('LOOP', body))
        for body in [full.replace('q[i]', 'if (en) q[i]'),
                     full.replace('q[i]', 'if (i != 3 || en) q[i]'),
                     'for (i = 0; i < n; i = i + 1) q[i] = b[i];',
                     'begin : loop for (i = 0; i < 8; i = i + 1) '
                     'begin if (en) disable loop; q[i] = a[i]; end end',
                     'begin for (i = 0; i < 4; i = i + 1) q[i] = a[i]; if (en) q[7:4] = 0; end']:
            with self.subTest(body=body):
                f, = self.inspect(s.replace('LOOP', body), ['KL-RTL-003'], 1)
                self.assertEqual(f['evidence']['variable'], 'q')

    def test_loop_index_changed_in_body(self):
        s = """module m(input wire [7:0] a, output reg [7:0] q);
  integer i;
  task skip; i = i + a[0]; endtask
  always @(*) for (i = 0; i < 8; i = i + 1) begin q[i] = a[i]; skip; end
endmodule"""
        r = self.check(1, self.write(s))
        self.assertIn('KL-RTL-003', ids(r))

    def test_loop_index_is_not_a_latch(self):
        s = """module m(input wire en, clk, input wire [7:0] a, input integer n, output reg [7:0] q);
  integer i, j;
  reg [7:0] r;
  always @(*) begin q = 0; if (en) LOOP end
  OTHER
endmodule"""
        loop = 'for (i = 0; i < 8; i = i + 1) q[i] = a[7-i];'
        nested = 'for (i = 0; i < n; i = i + 1) for (j = 0; j < 4; j = j + 1) q[j] = a[i];'
        for body, other in [(loop, ''), (nested, ''),
                            (loop, 'always @(posedge clk) ' + loop.replace('q[i] =', 'r[i] <=')),
                            ('for (i = 0, j = i; i < 8; i = i + 1) q[i] = a[j];', '')]:
            with self.subTest(body=body, other=other):
                self.inspect(s.replace('LOOP', body).replace('OTHER', other))
        # Report the index if anything can read the value kept from an earlier run.
        for body, other in [(f'begin {loop} q[0] = i; end', ''),
                            (loop, 'wire [7:0] w = i;'),
                            (loop, 'always @(posedge clk) r <= i;'),
                            (loop, 'child u(i);'),
                            (loop.replace('q[i] =', 'fork q[i] =') + ' join_none', ''),
                            ('for (i = j, j = 0; j < 8; j = j + 1) q[j] = a[i];', '')]:
            with self.subTest(body=body, other=other):
                src = s.replace('LOOP', body).replace('OTHER', other)
                r = self.check(1, self.write(src + '\nmodule child(input integer x); endmodule'))
                kept = {f['evidence']['variable'] for f in r['findings'] if f['ruleId'] == 'KL-RTL-003'}
                self.assertEqual(kept, {'j' if 'i = j' in body else 'i'})
        # A port or a hierarchical name also exposes it.
        port = s.replace('integer i, j;', 'integer j;').replace('q);', 'q, output integer i);')
        self.assertIn('KL-RTL-003', ids(self.check(1, self.write(
            port.replace('LOOP', loop).replace('OTHER', '')))))
        top = """
module top(input wire en, clk, input wire [7:0] a, input integer n, output wire [7:0] p, q, output integer i);
  m u(.q(p), .*);
  m v(.*);
  assign i = v.i;
endmodule"""
        self.assertIn('KL-RTL-003', ids(self.check(1, self.write(
            s.replace('LOOP', loop).replace('OTHER', '') + top))))

    def test_initializer_drivers(self):
        s = 'module m(input logic a,b, output logic q); logic t=a^b; assign q=t; endmodule'
        f, = self.inspect(s, ['KL-RTL-002'])
        self.assertEqual(len(f['originalDiagnostics']), 2)
        self.assertEqual(f['evidence']['references'], ['a', 'b'])
        self.inspect(s.replace('logic t', 'wire t'))
        self.inspect(s.replace('a^b', "1'b0"))
        self.inspect(s.replace('assign q=t;', 'always_comb t=b; assign q=t;'),
                     ['slang/static-init-value'] * 2)
        self.inspect('''module m(input logic a, output logic q);
  function automatic logic fn(input logic x);
    logic y=x; return y;
  endfunction
  assign q=fn(a);
endmodule''')

    def test_generates_and_instances(self):
        s = '''module dut(input logic signed [7:0] x, output logic [3:0] y);
  if (0) begin : off assign y = x[3:0] >>> 1; end
  else begin : on_branch assign y = x[3:0]; end
endmodule'''
        self.inspect(s)
        s = '''module dut(input logic signed [7:0] x, output logic [3:0] y);
  assign y = x[3:0] >>> 1;
endmodule
module top(input logic signed [7:0] x, output logic [3:0] a,b);
  dut u1(x,a), u2(x,b);
endmodule'''
        f, = self.inspect(s, ['KL-RTL-001'])
        self.assertEqual(sorted(f['instances']), ['top.u1', 'top.u2'])
        s = '''module m(input logic signed [7:0] x, output logic [3:0] a,b);
  assign a=x[3:0] >>> 1; assign b=x[3:0] >>> 2;
endmodule'''
        a, b = self.inspect(s, ['KL-RTL-001'] * 2)
        self.assertNotEqual(a['location']['column'], b['location']['column'])

    def test_nested_cached_instances(self):
        leaf = (CASES / 'shift.sv').read_text()
        mid = '''module mid(input logic signed [15:0] i, output logic [7:0] o);
  if (1) begin : stage
    shift sub(i, o);
  end
endmodule
module top(input logic signed [15:0] x, output logic [7:0] a,b);
  mid u[0:1](x,{a,b});
endmodule'''
        paths = ['top.u[0].stage.sub', 'top.u[1].stage.sub']
        f, = self.inspect(leaf + mid, ['KL-RTL-001'])
        self.assertCountEqual(f['instances'], paths)
        trunc = leaf.replace('sample[7:0] >>> 1', '$unsigned(sample)')
        f, = self.inspect(trunc + mid, ['slang/width-trunc'])
        self.assertCountEqual(f['instances'], paths)

    def test_parameterized_ports(self):
        ports = '''module child #(parameter int W=3) (input logic[W-1:0] x); endmodule
module mid #(parameter int W=3) (input logic[7:0] x);
  child #(.W(W)) u(x);
endmodule
module top(input logic [7:0] x,y,z);
  mid #(.W(8)) a(x);
  mid #(.W(7)) b(y);
  mid #(.W(3)) c(z);
endmodule'''
        outputs = ports.replace('input', 'output').replace('); endmodule', "); assign x='0; endmodule")
        for src, name, key in [(ports, 'trunc', 'toWidth'), (outputs, 'expand', 'fromWidth')]:
            with self.subTest(direction=name):
                fs = self.inspect(src, ['slang/port-width-' + name] * 2)
                self.assertEqual({f['evidence'][key]: f['instances'] for f in fs},
                                 {7: ['top.b.u'], 3: ['top.c.u']})

    def test_synthesis_policy(self):
        port = "module m(input logic clk,a, output logic q); always @(posedge clk) q <= #1 a; endmodule"
        io = 'module m; integer f; initial begin f=$fopen("absent","w"); $fclose(f); end endmodule'
        new = 'module m; int queue[]; initial queue = new[3]; endmodule'
        cls = 'module m; class C; endclass C item; initial item = new; endmodule'
        for source, expected in [(port, ['KL-SYNTH-001']), (io, ['KL-SYNTH-003'] * 2),
                                 (new, ['KL-SYNTH-002']), (cls, ['KL-SYNTH-002'])]:
            with self.subTest(src=source):
                self.inspect(source)
                findings = self.inspect(source, expected, 1, '--synthesis', 'portable')
                for f in findings:
                    self.assertEqual(f['evidence']['policy'], 'portable')
                    self.assertTrue(f['relatedLocations'])
        self.assertFalse((self.work / 'absent').exists())
        self.inspect(port.replace('#1 ', ''), [], 0, '--synthesis', 'portable')
        self.check(2, '--profile', 'tb', '--synthesis', 'portable', self.write(port))
        self.check(2, '--synthesis', 'unknown', self.write(port))


if __name__ == '__main__':
    unittest.main()
