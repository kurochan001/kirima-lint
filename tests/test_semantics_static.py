# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Static initializers, static recursion and reads next to continuous assignments."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

INIT = 'KL-TB-033'
RECURSION = 'KL-TB-034'
NET = 'KL-TB-035'


class SemanticsStaticTest(SemanticsCase):
    def init(self, line, count=0):
        return self.lint(f'''module m;
  int a = 1;
  int q[$] = '{{1, 2}};
  localparam int P = 4;
  const int k = 3;
  initial begin
    {line}
    $display("%p", v);
  end
endmodule''', INIT, count)

    def test_initializer_reads_a_changing_value(self):
        for line, name in (('static int v = a + 1;', 'a'), ('static time v = $time;', '$time'),
                           ('static int v = q.pop_front();', 'q'),
                           ('static int v = $clog2(a);', 'a')):
            with self.subTest(line=line):
                source, (item,) = self.init(line, 1)
                self.assertEqual(item['evidence'],
                                 {'variable': 'v', 'source': name, 'lifetime': 'static'})
                self.assertEqual(span(source, item['location']), name)
                self.assertTrue(self.related(source, item)[0].startswith('v = '))

    def test_fixed_or_automatic_initializers(self):
        for line in ('static int v = P + k;', 'automatic int v = a + 1;', 'int v; v = a + 1;',
                     'static int v = $bits(a);', 'static int v = $size(q);',
                     'static int v = $urandom;'):
            with self.subTest(line=line):
                self.init(line)

    def test_subroutines_loops_and_module_scope(self):
        self.lint('''module m;
  int a = 1, b = a;
  function int last(input int v);
    static int prev = v;
    return prev;
  endfunction
  initial begin
    for (int i = a; i < 3; i++) $display(last(i), b);
  end
endmodule''', INIT, 1)
        self.lint('''module automatic m;
  int a = 1;
  initial begin
    int v = a;
    $display(v);
  end
endmodule''', INIT)

    def recurse(self, body, head='function int f(input int n);', count=0, tail='endfunction'):
        return self.lint(f'''module m;
  {head}
    {body}
  {tail}
endmodule''', RECURSION, count)

    def test_shared_value_needed_after_the_call(self):
        for body, shared in (('if (n <= 1) return 1; return n * f(n - 1);', 'n'),
                             ('if (n <= 1) return n; return f(n - 1) + f(n - 2);', 'n'),
                             ('int t; if (n <= 1) return 1; t = n; f = f(n - 1); f = f + t;', 't')):
            with self.subTest(body=body):
                source, (item,) = self.recurse(body, count=1)
                self.assertEqual(item['evidence'],
                                 {'subroutine': 'f', 'shared': shared, 'lifetime': 'static'})
                self.assertEqual(span(source, item['location']), 'f(n - 1)')
        self.recurse('if (n > 0) begin walk(n - 1); $display(n); end',
                     'task walk(input int n);', 1, 'endtask')
        self.recurse('for (int i = 0; i < n; i++) walk(n - 1);', 'task walk(input int n);', 1,
                     'endtask')

    def test_safe_recursion(self):
        self.recurse('if (n <= 1) return 1; return n * f(n - 1);',
                     'function automatic int f(input int n);')
        self.recurse('if (n <= 1) return 1; return f(n - 1);')
        self.recurse('if (n > 0) begin $display(n); walk(n - 1); end', 'task walk(input int n);',
                     tail='endtask')
        self.recurse('return n + 1;')

    def test_value_replaced_after_the_call(self):
        head, tail = 'task walk(input int n, output int r);', 'endtask'
        for body in ('int t; if (n <= 1) return 1; t = f(n - 1); return t;',
                     'int t; if (n <= 1) return 1; f = f(n - 1); t = 2; return t;',
                     'int t; if (n <= 1) return 1; f = f(n - 1); if (f > 2) begin t = 2; f = t; end'):
            with self.subTest(body=body):
                self.recurse(body)
        self.recurse('int t; r = 0; if (r > 9) begin walk(1, t); r = t; end', head, tail=tail)
        for body, shared in (('int t; if (n <= 1) return 1; t = f(n - 1); return t + n;', 'n'),
                             ('int t; if (n <= 1) return 1; t = f(n - 1) + t; return 0;', 't'),
                             ('int t; if (n <= 1) return 1; f = f(n - 1); if (f > 2) t = 2;'
                              ' return t;', 't')):
            with self.subTest(body=body):
                _, (item,) = self.recurse(body, count=1)
                self.assertEqual(item['evidence']['shared'], shared)

    def test_class_methods_are_automatic(self):
        self.lint('''module m;
  class c;
    function int f(input int n);
      return n <= 1 ? 1 : n * f(n - 1);
    endfunction
  endclass
endmodule''', RECURSION)

    def net(self, body, count=0, driver='assign y = a + b;'):
        return self.lint(f'''module m;
  logic [7:0] a, b;
  wire [7:0] y;
  logic [7:0] copy;
  {driver}
  task automatic pause; #1; endtask
  function automatic void note(input logic [7:0] v); endfunction
  initial begin
    {body}
  end
endmodule''', NET, count)

    def test_read_without_waiting(self):
        for body in ("a = 1; if (y !== 1) $display(y);", "a = 1; copy = y;", "a[0] = 1; note(y);",
                     "a = 1; if (b == 0) $display(y);",
                     "for (int i = 0; i < 3; i++) begin a = 8'(i); note(y); end"):
            with self.subTest(body=body):
                source, (item,) = self.net(body, 1)
                self.assertEqual(item['evidence'], {'output': 'y', 'input': 'a'})
                self.assertEqual(span(source, item['location']), 'y')
                write, assign = self.related(source, item)
                self.assertTrue(write.startswith('a'))
                self.assertTrue(assign.startswith('y = a + b'))
        # One report covers every read of the output until the next write.
        self.net('a = 1; b = 2; $display(y); $display(y);', 1)
        self.net('a = 1; $display(y); b = 2; $display(y);', 2)

    def test_chained_assignments(self):
        source, (item,) = self.net('a = 1; $display(y);', 1,
                                   'wire [7:0] mid = a + 1; assign y = mid;')
        self.assertEqual(item['evidence'], {'output': 'y', 'input': 'a'})

    def test_waits_and_unrelated_reads(self):
        for body in ("a = 1; #1; note(y);", "a = 1; #1 note(y);", "a = 1; pause(); note(y);",
                     "a = 1; wait (y == 1); note(y);", "a = 1; @(y); note(y);",
                     "a = 1; $strobe(y);", "$monitor(y); a = 1;", "a = 1; note(a);",
                     "copy = y; a = 1;", "a <= 1; note(y);", "a = 1; assert #0 (y == 1);",
                     "if (b) a = 1; else note(y);", "a = y;",
                     "a = 1; fork #1 note(y); join",
                     "a = 1; release y;", "a = 1; force y = 2;"):
            with self.subTest(body=body):
                self.net(body)
        self.net('a = 1; note(y);', driver='assign #1 y = a;')
        self.net('a = 1; note(y);', driver='assign y = copy;')


if __name__ == '__main__':
    unittest.main()
