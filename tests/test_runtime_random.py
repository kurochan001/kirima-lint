# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check the sign and range of remainders taken from $random."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RULE = 'KL-RAND-005'


class RuntimeRandomTest(CliTestCase):
    def inspect(self, body, text=None):
        source = f"""module demo;
  localparam int N = 8;
  int value, limit = 5, seed;
  bit [2:0] three;
  bit [3:0] four;
  int mem[16];
  initial begin
    {body}
  end
endmodule
"""
        path = self.write(source)
        args = ('--profile', 'tb', path)
        base = ids(self.check(self.invoke(*args).returncode, *args))
        code = self.invoke(*args, '--check', RULE).returncode
        result = self.check(code, *args, '--check', RULE)
        found = [f for f in result['findings'] if f['ruleId'] == RULE]
        self.assertEqual(len(result['findings']) - len(found), len(base))
        self.assertEqual(len(found), int(text is not None))
        if text:
            f, = found
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(span(source.encode(), f['location']), text)
            return f['evidence']

    def test_signed_remainder(self):
        e = self.inspect('value = $random % 10;', '$random % 10')
        self.assertEqual(e, dict(function='$random', divisor=10, minimum=-9, maximum=9))
        e = self.inspect('value = $random(seed) % -10;', '$random(seed) % -10')
        self.assertEqual(e['minimum'], -9)
        self.assertEqual(self.inspect('value = $random % limit;', '$random % limit'),
                         dict(function='$random'))
        self.assertEqual(self.inspect('value = $random % N;', '$random % N')['divisor'], 8)
        self.inspect('mem[$random % 16] = 1;', '$random % 16')

    def test_truncated_remainder(self):
        # Four bits hold 0 to 15, but -1 becomes 15 when the divisor is 8 or 10.
        self.inspect("four = 4'($random % 8);", '$random % 8')
        self.inspect("four = 4'($random % 10);", '$random % 10')
        self.inspect("three = 3'($random % 8);")
        self.inspect("three = 3'($random % N);")
        self.inspect("four = 4'($random % 16);")

    def test_truncated_branches(self):
        self.inspect('three = limit > 2 ? $random % 8 : 0;')
        self.inspect('three = limit > 2 ? 0 : limit > 1 ? $random % 8 : 1;')
        self.inspect('four = limit > 2 ? $random % 8 : 0;', '$random % 8')
        self.inspect('three = limit > 2 ? $random % 10 : 0;', '$random % 10')
        self.inspect('three = $random % 8 > 2 ? 1 : 0;', '$random % 8')
        self.inspect('three = limit > 2 ? ($random % 8) + 1 : 0;', '$random % 8')

    def test_nonnegative_sources(self):
        for expr in ('{$random} % 10', '$unsigned($random) % 10', "$random % 32'd10",
                     '$urandom % 10', '$urandom_range(9)', '$random % 1', '$random / 10',
                     '$random & 7'):
            with self.subTest(expr=expr):
                self.inspect(f'value = {expr};')


if __name__ == '__main__':
    unittest.main()
