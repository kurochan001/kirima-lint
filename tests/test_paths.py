# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Cross the supported clock, reset and path choices in one mixed invocation."""
from collections import Counter
from itertools import product
import unittest

from harness import CASES, CliTestCase
from test_editor import span


RACE, RESET, RETURN = 'KL-RTL-012', 'KL-RTL-013', 'KL-UVM-003'
EDGES = ('posedge', 'negedge')
BOOL = (False, True)


def transfers():
    for i, (width, edge, read_edge, different, blocking, reverse) in enumerate(
            product((1, 8), EDGES, EDGES, BOOL, BOOL, BOOL)):
        op = '=' if blocking else '<='
        clock = 'other' if different else 'clk'
        writer = f'  always @({edge} clk) stage {op} d;'
        reader = f'  always @({read_edge} {clock}) q <= stage;'
        lines = [f'module pipe_{i}(input logic clk, other, input logic [{width - 1}:0] d);',
                 f'  logic [{width - 1}:0] stage, q;',
                 *([reader, writer] if reverse else [writer, reader]),
                 'endmodule']
        expected = blocking and not different and edge == read_edge
        yield lines, (2 if reverse else 3, 'stage') if expected else None


def resets():
    for i, (width, edge, low, reverse, complete) in enumerate(
            product((1, 8), EDGES, BOOL, BOOL, BOOL)):
        events = [edge + ' clk', ('negedge' if low else 'posedge') + ' rst']
        if reverse:
            events.reverse()
        guard = '!rst' if low else 'rst'
        clear_data = "q <= '0;" if complete else ''
        lines = [f'module regs_{i}(input logic clk, rst, input logic [{width - 1}:0] d);',
                 f'  logic [{width - 1}:0] q;',
                 '  logic valid;',
                 f'  always_ff @({events[0]} or {events[1]}) begin',
                 f"    if ({guard}) begin valid <= 1'b0; {clear_data} end",
                 "    else begin valid <= 1'b1; q <= d; end",
                 '  end',
                 'endmodule']
        yield lines, None if complete else (5, 'q')


def objections():
    for i, (name, explicit, wrap, balanced) in enumerate(
            product(('halt', 'stop_now'), BOOL, BOOL, BOOL)):
        guard = 'this.' + name if explicit else name
        drop = 'phase.drop_objection(this);'
        early = (drop + ' ' if balanced else '') + 'return;'
        if balanced or wrap:
            label = ' : done' if wrap else ''
            early = f'begin{label} {early} end'
        lines = [f'  class driver_{i} extends uvm_component;',
                 f'    bit {name};',
                 '    virtual task run_phase(uvm_phase phase);',
                 '      phase.raise_objection(this);',
                 f'      if ({guard}) {early}',
                 f'      {drop}',
                 '    endtask',
                 '  endclass']
        yield lines, None if balanced else (4, 'return')


class PathsTest(CliTestCase):
    def test_conditional_matrix(self):
        lines = []
        expected = []
        for i, (width, op, default, both) in enumerate(
                product((1, 8), ('^', '&', '|', '~^'), BOOL, BOOL)):
            vector = f'logic [{width - 1}:0]'
            lines.extend([f'module comb_{i}(input logic en, input {vector} a, b, output {vector} q);',
                          '  always_comb begin'])
            if default:
                lines.append("    q = '0;")
            lines.append('    if (en) q = a;' + (' else q = b;' if both else ''))
            lines.append(f'    q = q {op} b;')
            if not default and not both:
                expected.append(len(lines))
            lines.extend(['  end', 'endmodule'])
        source = '\n'.join(lines) + '\n'
        path = self.write(source, 'rtl/comb.sv')
        args = ('--profile', 'mixed', '--rtl-dir', 'rtl', path)
        self.assertTrue(self.check(0, *args)['clean'])
        findings = self.check(0, *args, '--check', 'KL-RTL-014', '--check', 'KL-RTL-005')['findings']
        self.assertEqual([f['location']['line'] for f in findings], expected)
        for f in findings:
            self.assertEqual(f['ruleId'], 'KL-RTL-014')
            self.assertEqual(span(source.encode(), f['location']), 'q')
            self.assertEqual(f['location']['column'], 9)
            self.assertEqual(f['severity'], 'advice')

    def test_experimental_matrix(self):
        rtl, tb = 'rtl/clock.sv', 'tb/paths.sv'
        prefix = (CASES / 'objection.sv').read_text().split('  class driver extends')[0]
        sources = {rtl: [], tb: prefix.splitlines()}
        expected = Counter()
        for rule, path, variants in [(RACE, rtl, transfers()), (RESET, rtl, resets()),
                                     (RETURN, tb, objections())]:
            for lines, target in variants:
                if target:
                    index, token = target
                    line = len(sources[path]) + index + 1
                    expected[(rule, path, line, token)] += 1
                sources[path].extend(lines)
        sources[tb].append('endmodule')
        bodies = {path: '\n'.join(lines) + '\n' for path, lines in sources.items()}
        args = ['--profile', 'mixed', '--rtl-dir', 'rtl', '--tb-dir', 'tb']
        paths = [self.write(src, path) for path, src in bodies.items()]
        self.assertTrue(self.check(0, *args, *paths)['clean'])
        for rule in (RACE, RESET, RETURN):
            args.extend(['--check', rule])
        observed = Counter()
        for f in self.check(0, *args, *paths)['findings']:
            loc = f['location']
            path = loc['path']
            self.assertEqual(f['severity'], 'advice')
            token = span(bodies[path].encode(), loc)
            observed[(f['ruleId'], path, loc['line'], token)] += 1
        self.assertEqual(observed, expected)


if __name__ == '__main__':
    unittest.main()
