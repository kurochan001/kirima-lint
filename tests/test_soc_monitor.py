# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Fixed-latency bus properties and ordering of monitor termination."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

PAIR, END = 'KL-SVA-018', 'KL-TB-030'
CLOCK = '@(posedge clk) disable iff (!rst_n)'
ACCEPTED = f'assert property ({CLOCK} d_req && d_gnt |=> d_valid);'
IDLE = f'assert property ({CLOCK} !(d_req && d_gnt) |=> !d_valid);'
WATCH = f'''assert property ({CLOCK} issued |=> d_valid)
    else $display("no response");'''
STOP = '''always @(posedge clk) begin
    if (rst_n) begin
      if (d_valid !== expected) begin
        $display("mismatch");
        $finish;
      end
    end
  end'''


def module(body, name='demo'):
    return f'''module {name}(input logic clk, other, rst_n, clear, issued, expected,
                   input logic d_req, d_gnt, d_valid, i_req, i_gnt, i_valid);
  {body}
endmodule
'''


class SocMonitorTest(CliTestCase):
    def inspect(self, source, rule, count=1):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(result), [rule] * count)
        for f in result['findings']:
            self.assertEqual(f['severity'], 'advice')
            self.assertTrue(f['relatedLocations'])
        return result['findings']

    def test_either_half(self):
        for check, missing, token in [(ACCEPTED, 'idle', 'd_valid'), (IDLE, 'accepted', '!d_valid')]:
            with self.subTest(missing=missing):
                src = module('test_response: ' + check)
                f, = self.inspect(src, PAIR)
                self.assertEqual(span(src.encode(), f['location']), token)
                self.assertEqual(f['evidence'], dict(clock='posedge clk', request='d_req',
                                 grant='d_gnt', response='d_valid', missingCheck=missing))

    def test_complementary_properties(self):
        for cond in ['!(d_req && d_gnt)', '!(d_gnt && d_req)', '!d_req || !d_gnt']:
            with self.subTest(cond=cond):
                other = IDLE.replace('!(d_req && d_gnt)', cond)
                self.inspect(module(other + '\n' + ACCEPTED), PAIR, 0)
        # Complementary direction on another bus is not sufficient.
        src = module(ACCEPTED + '\n' + IDLE.replace('d_', 'i_'))
        found = self.inspect(src, PAIR, 2)
        self.assertCountEqual([x['evidence']['response'] for x in found], ['i_valid', 'd_valid'])

    def test_pair_requires_same_clock_reset_and_scope(self):
        for old, new in [('clk', 'other'), ('posedge', 'negedge'), ('!rst_n', 'rst_n'),
                         ('!rst_n', '!clear'), ('disable iff (!rst_n)', '')]:
            with self.subTest(change=new):
                self.inspect(module(ACCEPTED + '\n' + IDLE.replace(old, new)), PAIR, 2)
        self.inspect(module(ACCEPTED) + module(IDLE, 'other_demo'), PAIR, 2)
        self.inspect(module(ACCEPTED + '\n' + IDLE.replace('assert', 'assume')), PAIR)

    def test_default_disable(self):
        # IEEE 1800-2023 16.15. The default supplies a missing disable iff.
        bare = ACCEPTED.replace(' disable iff (!rst_n)', '')
        self.inspect(module(bare + '\n' + IDLE), PAIR, 2)
        for reset, count in [('!rst_n', 0), ('rst_n', 2), ('clear', 2)]:
            with self.subTest(reset=reset):
                default = f'default disable iff ({reset});\n  '
                self.inspect(module(default + bare + '\n' + IDLE), PAIR, count)
        default = 'default disable iff (!rst_n);\n  '
        watch = WATCH.replace(' disable iff (!rst_n)', '')
        self.inspect(module(default + watch + '\n' + STOP), END)
        in_reset = STOP.replace('if (rst_n)', 'if (!rst_n)')
        self.inspect(module(default + watch + '\n' + in_reset), END, 0)
        self.inspect(module(watch + '\n' + in_reset), END)

    def test_other_bus_shapes(self):
        for old, new in [('d_req', 'i_req'), ('d_valid', 'i_valid'), ('|=>', '|->'),
                         ('&&', '||'), ('d_gnt', 'd_gnt && issued'),
                         ('d_valid', '##1 d_valid'), ('d_valid', '!d_valid'),
                         ('!rst_n', '!rst_n || clear'), ('assert', 'assume')]:
            with self.subTest(change=new):
                self.inspect(module(ACCEPTED.replace(old, new)), PAIR, 0)

        path = self.write(module(ACCEPTED.replace('assert', 'cover')))
        for checks in [(), ('--check', PAIR)]:
            self.assertEqual(ids(self.check(1, '--profile', 'tb', *checks, path)),
                             ['slang/vacuous-cover'])

    def test_monitor_termination(self):
        for change in ['d_valid !== expected', 'expected !== d_valid',
                       'i_valid !== expected || d_valid !== expected']:
            with self.subTest(change=change):
                src = module(STOP.replace('d_valid !== expected', change) + '\n' + WATCH)
                f, = self.inspect(src, END)
                self.assertEqual(span(src.encode(), f['location']), '$finish')
                self.assertEqual(f['evidence'], dict(clock='posedge clk', signal='d_valid',
                                                    action='$display'))
        for delay in ['#0;', '#0']:
            with self.subTest(delay=delay):
                self.inspect(module(WATCH + '\n' + STOP.replace('$finish', delay + ' $finish')), END)

    def test_stop_controls(self):
        for old, new in [('$finish', '#1; $finish'), ('$finish', '@(negedge clk); $finish'),
                         ('if (rst_n)', '#1; if (rst_n)'), ('if (rst_n)', 'if (!rst_n)'),
                         ('clk', 'other'), ('posedge', 'negedge'), ('d_valid', 'i_valid'),
                         ('!==', '==='), ('$finish', '$stop')]:
            with self.subTest(change=new):
                self.inspect(module(WATCH + '\n' + STOP.replace(old, new)), END, 0)
        for check in [WATCH.split('else')[0] + ';', WATCH.replace('else ', 'else #2 '),
                      WATCH.replace('d_valid', 'i_valid')]:
            with self.subTest(check=check):
                self.inspect(module(check + '\n' + STOP), END, 0)
        self.inspect(module(WATCH) + module(STOP, 'other_demo'), END, 0)

    def test_two_channels_one_exit(self):
        both = WATCH + '\n' + WATCH.replace('d_valid', 'i_valid')
        src = module(both + '\n' + STOP.replace('d_valid !==', 'i_valid !== expected || d_valid !=='))
        self.inspect(src, END)
        self.inspect(src, PAIR, 0)


if __name__ == '__main__':
    unittest.main()
