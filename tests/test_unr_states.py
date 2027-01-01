# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Constant state sets and the guarded unit-step counter."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

STATE, LIMIT = 'KL-RTL-037', 'KL-RTL-038'
OPTIONS = ('--profile', 'rtl', '--check', STATE, '--check', LIMIT)
FSM = """module m(input logic clk, en, input logic [1:0] d);
  logic [1:0] q = 2'd0;
  always_ff @(posedge clk) begin
    if (en) begin
      case (q)
        2'd0: q <= 2'd1;
        2'd1: q <= 2'd2;
        2'd2: q <= 2'd0;
        2'd3: q <= 2'd0;
        default: q <= 2'd0;
      endcase
    end
  end
endmodule
"""
COUNTER = """module m(input logic clk, rst_n, en, input logic [3:0] d);
  logic [3:0] c = '0;
  always_ff @(posedge clk) begin
    if (!rst_n) c <= '0;
    else if (en) begin
      if (c == 4'd9) c <= 4'd0;
      else if (c > 4'd9) c <= 4'd1;
      else c <= c + 4'd1;
    end
  end
endmodule
"""


class UnrStatesTest(CliTestCase):
    def inspect(self, src, *rules):
        path = self.write(src)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', path)), [])
        report = self.check(0, *OPTIONS, path)
        self.assertCountEqual(ids(report), rules)
        self.assertTrue(all(f['severity'] == 'advice' for f in report['findings']))
        return [(span(src.encode(), f['location']), f) for f in report['findings']]

    def test_selector(self):
        (text, f), = self.inspect(FSM, STATE)
        self.assertEqual(text, "2'd3")
        self.assertEqual(f['evidence'], dict(selector='q', value=3, initial=0,
                                             knownValues=[0, 1, 2], target='case'))
        self.assertEqual(f['relatedLocations'][0]['line'], 2)
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', '--check', LIMIT, 'input.sv')), [])
        if_test = FSM.replace("        2'd3: q <= 2'd0;\n", '').replace(
            'if (en)', "if (q == 2'd3)")
        (text, f), = self.inspect(if_test, STATE)
        self.assertEqual(text, "q == 2'd3")
        self.assertEqual(f['evidence']['target'], 'if')

    def test_other_state_sources(self):
        for change in [
            ("= 2'd0;", "= 2'd3;"), ("= 2'd0;", ";"), ("= 2'd0;", "= 2'bxx;"),
            ("default: q <= 2'd0", "default: q <= 2'd3"), ("q <= 2'd1", 'q <= d'),
            ("q <= 2'd1", "q <= 2'bxx"), ("q <= 2'd1", "q[0] <= 1'b1"),
            ('always_ff', 'always'), ('posedge', 'negedge'),
        ]:
            with self.subTest(change=change):
                self.inspect(FSM.replace(*change, 1))
        self.inspect(FSM + """module top;
  m dut(1'b0, 1'b1, 2'd0);
  initial force dut.q = 2'd3;
endmodule""")

    def test_side_effect_in_delay(self):
        for effect in ("(q = 2'd3)", 'q++'):
            src = FSM.replace('  always_ff', '  logic x;\n  always_ff')
            self.inspect(src.replace('if (en)', f"x <= #({effect}) 1'b1;\n    if (en)"))

    def test_child_ref_can_change_state(self):
        self.inspect(FSM.replace('endmodule', """  helper sub(q);
endmodule
module helper(ref logic [1:0] q);
  initial force q = 2'd3;
endmodule"""))
        self.inspect(COUNTER.replace('endmodule', """  helper sub(c);
endmodule
module helper(ref logic [3:0] c);
  initial force c = 4'd11;
endmodule"""))

    def test_modport_can_change_state(self):
        src = """interface bus(input logic clk, en);
  logic [1:0] q = 2'd0;
  logic [1:0] spare;
  always_ff @(posedge clk) if (en)
    case (q)
      2'd0: q <= 2'd1;
      2'd1: q <= 2'd2;
      2'd2: q <= 2'd0;
      2'd3: q <= 2'd0;
      default: ;
    endcase
  modport tb(PORTS);
endinterface
module top(input logic clk, en);
  bus b(clk, en);
  bench t(b);
endmodule
module bench(bus.tb p);
  initial ACTION;
endmodule
"""
        for ports, action, rules in [
                ('ref q', "force p.q = 2'd3", ()), ('output q', "force p.q = 2'd3", ()),
                ('output .state(q)', "force p.state = 2'd3", ()),
                ('output spare, input q', "force p.spare = 2'd3", (STATE,)),
                ('input q', '$display(p.q)', (STATE,))]:
            with self.subTest(ports=ports):
                self.inspect(src.replace('PORTS', ports).replace('ACTION', action), *rules)

    def test_unit_step(self):
        (text, f), = self.inspect(COUNTER, LIMIT)
        self.assertEqual(text, "c > 4'd9")
        self.assertEqual(f['evidence'], dict(counter='c', limit=9, initial=0, step=1))
        self.assertEqual([r['line'] for r in f['relatedLocations']], [6, 8, 2])
        self.assertEqual(ids(self.check(0, '--profile', 'rtl', '--check', STATE, 'input.sv')), [])

    def test_counter_controls(self):
        for change in [
            ("= '0;", "= 4'd10;"), ("c <= '0;", "c <= d;"), ("c <= '0;", "c <= 4'd12;"),
            ("c + 4'd1", "c + 4'd2"), ("c + 4'd1", "d + 4'd1"),
            ("c + 4'd1", "c - 4'd1"), ("c > 4'd9", "c > 4'd8"),
            ('c >', 'd >'), ('c ==', 'd =='), ('posedge clk', 'posedge clk or negedge rst_n'),
            ("c <= 4'd1", "c <= 4'd11"), ("= '0;", ";")
        ]:
            with self.subTest(change=change):
                self.inspect(COUNTER.replace(*change, 1))


if __name__ == '__main__':
    unittest.main()
