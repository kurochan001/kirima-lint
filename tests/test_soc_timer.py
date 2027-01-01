# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check the distinct equality boundaries of MTIP and PLIC notification."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

TIMER, PLIC = 'KL-RTL-055', 'KL-RTL-057'

TIME = """module demo(input logic [63:0] mtime, mtimecmp, output wire timer_irq);
  assign timer_irq = mtime > mtimecmp;
endmodule
"""
IRQ = """module demo(input logic pending, enabled,
            input logic [2:0] source_priority, threshold_value,
            output wire supervisor_irq);
  assign supervisor_irq = pending && enabled && (source_priority >= threshold_value);
endmodule
"""


class SocTimerTest(CliTestCase):
    def inspect(self, src, checks=(TIMER, PLIC), lang='en'):
        args = ['--profile', 'rtl', '--lang', lang]
        for rule in checks:
            args.extend(['--check', rule])
        return self.check(0, *args, self.write(src))

    def test_diagnostic(self):
        for src, rule, target, left, right, op, expected, width in (
            (TIME, TIMER, 'timer_irq', 'mtime', 'mtimecmp', '>', '>=', 64),
            (IRQ, PLIC, 'supervisor_irq', 'source_priority', 'threshold_value', '>=', '>', 3),
        ):
            with self.subTest(rule=rule):
                self.assertEqual(ids(self.inspect(src, ())), [])
                self.assertEqual(ids(self.inspect(src, (PLIC if rule == TIMER else TIMER,))), [])
                item, = self.inspect(src)['findings']
                self.assertEqual(item['ruleId'], rule)
                self.assertEqual(item['severity'], 'advice')
                self.assertEqual(item['evidence'], dict(target=target, left=left, right=right,
                                                        operator=op, expectedOperator=expected,
                                                        width=width))
                self.assertEqual(span(src.encode(), item['location']), op)
                self.assertEqual([span(src.encode(), r) for r in item['relatedLocations']],
                                 [target, right])
                ja, = self.inspect(src, lang='ja')['findings']
                self.assertNotEqual(item['message'], ja['message'])
                for field in ['location', 'evidence', 'fingerprint']:
                    self.assertEqual(item[field], ja[field])

    def test_timer_direction_and_equality(self):
        for expr in ['mtime == mtimecmp', 'mtime < mtimecmp', 'mtime <= mtimecmp',
                     'mtimecmp < mtime', 'mtimecmp >= mtime', 'mtimecmp > mtime']:
            with self.subTest(expr=expr):
                item, = self.inspect(TIME.replace('mtime > mtimecmp', expr))['findings']
                self.assertEqual(item['ruleId'], TIMER)
                expected = '<=' if expr.startswith('mtimecmp') else '>='
                self.assertEqual(item['evidence']['expectedOperator'], expected)
                self.assertEqual(span(TIME.replace('mtime > mtimecmp', expr).encode(),
                                      item['relatedLocations'][1]), 'mtimecmp')

    def test_plic_direction_and_equality(self):
        for expr in ['source_priority == threshold_value', 'source_priority < threshold_value',
                     'threshold_value <= source_priority', 'threshold_value > source_priority']:
            with self.subTest(expr=expr):
                item, = self.inspect(IRQ.replace('source_priority >= threshold_value', expr))['findings']
                self.assertEqual(item['ruleId'], PLIC)
                expected = '<' if expr.startswith('threshold') else '>'
                self.assertEqual(item['evidence']['expectedOperator'], expected)

    def test_enabled_net_and_port_names(self):
        code = """module m(input wire [63:0] mtime_i, mtimecmp_i, input wire en);
          wire mtip_o = (mtimecmp_i < mtime_i) && en;
        endmodule"""
        self.assertEqual(ids(self.inspect(code)), [TIMER])
        self.assertEqual(ids(self.inspect(code.replace('<', '<='))), [])
        self.assertEqual(ids(self.inspect(code.replace('&& en', "&& 1'b0"))), [])
        for prefix, name in [('m', 'machine_irq'), ('s', 'supervisor_irq')]:
            code = f"""module m(input wire pending, input wire [15:0] {prefix}_enable,
              input wire [2:0] uart_priority, {prefix}_threshold, output wire {name});
              assign {name} = pending && {prefix}_enable[10] && uart_priority >= {prefix}_threshold;
            endmodule"""
            self.assertEqual(ids(self.inspect(code)), [PLIC])
            self.assertEqual(ids(self.inspect(code.replace('>=', '>'))), [])

    def test_timer_controls(self):
        for src in [TIME.replace('>', '>='), TIME.replace('mtime > mtimecmp', 'mtimecmp <= mtime'),
                    TIME.replace('timer_irq', 'timer_pulse'), TIME.replace('mtimecmp', 'timeout'),
                    TIME.replace('63:0', '31:0'), TIME.replace('logic [', 'logic signed ['),
                    TIME.replace('mtime > mtimecmp', '!(mtime < mtimecmp)'),
                    TIME.replace('mtime > mtimecmp', '(mtime > mtimecmp) || (mtime == mtimecmp)'),
                    TIME.replace('mtime >', "(mtime + 64'd1) >"),
                    TIME.replace('assign timer_irq', 'assign #1 timer_irq')]:
            with self.subTest(src=src):
                self.assertEqual(ids(self.inspect(src)), [])

    def test_plic_controls(self):
        for expr in ['source_priority > threshold_value', 'threshold_value < source_priority',
                     '!(source_priority <= threshold_value)',
                     'source_priority >= threshold_value && source_priority != threshold_value',
                     'source_priority[1:0] >= threshold_value[1:0]']:
            with self.subTest(expr=expr):
                self.assertEqual(ids(self.inspect(IRQ.replace('source_priority >= threshold_value',
                                                              expr))), [])
        for what, replacement in [('supervisor_irq', 'irq_n'), ('source_priority', 'score'),
                                  ('threshold_value', 'deadline'), ('logic [', 'logic signed [')]:
            self.assertEqual(ids(self.inspect(IRQ.replace(what, replacement))), [])


if __name__ == '__main__':
    unittest.main()
