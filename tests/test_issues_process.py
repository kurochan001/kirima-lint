# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Object members in implicit sensitivity, end of file and clock start."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

MEMBER = 'KL-TB-043'
FILE = 'KL-TB-045'
START = 'KL-TB-046'


class IssuesProcessTest(SemanticsCase):
    def member(self, process, count=0):
        return self.lint(f'''interface bus; logic v; parameter int W = 8; endinterface
module m(input logic en, input int a, output int y);
  class item;
    int n; const int k = 3; item other; virtual bus port;
    function int next(int x); return x + n; endfunction
    function int plus(int x); return x + 1; endfunction
    function void set(int x); n = x; endfunction
    function void add(int x); n += x; endfunction
    function void pass(int x); other.n = x; port.v = x[0]; other.set(x); endfunction
    function int far(); return other.n; endfunction
    function int ask(); return other.far(); endfunction
  endclass
  function void put(output int target, input int value); target = value; endfunction
  function automatic void step(ref int target); target = 1; endfunction
  function automatic int copy(const ref int value); return value; endfunction
  item c = new, d;
  virtual bus vif;
  {process}
endmodule''', MEMBER, count)

    def test_members_that_start_nothing(self):
        for process, site, member, handle, kind in (
                ('always_comb y = a + c.n;', 'c.n', 'n', 'class', 'always_comb'),
                ('always @* y = a + c.n;', 'c.n', 'n', 'class', 'always @*'),
                ('always_latch if (en) y = c.n;', 'c.n', 'n', 'class', 'always_latch'),
                ('always_comb y = c.next(a);', 'c.next(a)', 'next', 'class', 'always_comb'),
                ('always_comb y = c.far() + a;', 'c.far()', 'far', 'class', 'always_comb'),
                ('always_comb y = c.ask() + a;', 'c.ask()', 'ask', 'class', 'always_comb'),
                ('always_comb begin c.add(a); y = a; end', 'c.add(a)', 'add', 'class',
                 'always_comb'),
                ('always_comb y = c.other.n;', 'c.other.n', 'n', 'class', 'always_comb'),
                ('always_comb y = copy(c.n);', 'c.n', 'n', 'class', 'always_comb'),
                ('always_comb y = vif.v + a;', 'vif.v', 'v', 'virtual interface', 'always_comb'),
                ('always_comb if (vif.v) y = a; else y = 0;', 'vif.v', 'v', 'virtual interface',
                 'always_comb')):
            with self.subTest(process=process):
                source, (item,) = self.member(process, 1)
                self.assertEqual(item['evidence'],
                                 {'member': member, 'handle': handle, 'process': kind})
                self.assertEqual(span(source, item['location']), site)
        self.member('always_comb y = c.n + c.n + c.next(a);', 1)

    def test_members_that_need_no_event(self):
        for process in (
                'always_comb y = c.plus(a);', 'always_comb y = a + c.k;',
                'always_comb begin d = new; d.n = a; y = d.n; end',
                'always_comb begin c.n = a; y = a; end',
                'always_comb begin put(c.n, a); y = a; end',
                'always_comb begin step(c.n); y = a; end',
                'always_comb begin c.set(a); y = a; end',
                'always_comb begin c.pass(a); y = a; end',
                'always_comb begin c.other.set(a); c.other.n = a; y = a; end',
                'always @(a or c.n) y = a + c.n;', 'always @(posedge en) y = c.n;',
                'initial y = c.n;', 'always_comb y = a + vif.W;'):
            with self.subTest(process=process):
                self.member(process)

    def file(self, loop, count=0):
        return self.lint(f'''module m;
  int fd, n, data; string line; byte memory[4];
  initial begin
    fd = $fopen("a.txt", "r");
    {loop}
    $fclose(fd);
  end
endmodule''', FILE, count)

    def test_read_without_a_check(self):
        for condition in ('!$feof(fd)', '$feof(fd) == 0', '!$feof(fd) && n < 9'):
            for read, name in (('void\'($fgets(line, fd));', '$fgets'),
                               ('n = $fgets(line, fd);', '$fgets'),
                               ('n = $fscanf(fd, "%d", data);', '$fscanf'),
                               ('void\'($fread(memory, fd));', '$fread')):
                if 'n < 9' in condition and 'n =' in read:
                    continue
                with self.subTest(condition=condition, read=read):
                    source, (item,) = self.file(
                        f'while ({condition}) begin {read} $display(line, data); end', 1)
                    self.assertEqual(item['evidence'], {'read': name})
                    self.assertTrue(span(source, item['location']).startswith(name + '('))
                    end, = self.related(source, item)
                    self.assertTrue(end.startswith('$feof(fd)'))

    def test_read_with_a_check(self):
        for loop in (
                'while ($fgets(line, fd) != 0) $display(line);',
                'while (!$feof(fd)) if ($fgets(line, fd) != 0) $display(line);',
                'while (!$feof(fd)) begin n = $fgets(line, fd); if (n == 0) break; end',
                'while (!$feof(fd)) begin n = $fscanf(fd, "%d", data); if (n == 1) $display; end',
                'while (!$feof(fd)) begin data = $fgetc(fd); if (data == -1) break; end',
                'while ($feof(fd)) void\'($fgets(line, fd));',
                'while (!$feof(fd) && n != 0) begin n = $fgets(line, fd); $display(line); end',
                'while (!$feof(fd)) begin void\'($fgets(line, fd)); if ($feof(fd)) break;'
                ' $display(line); end',
                'while (!$feof(fd)) #1;'):
            with self.subTest(loop=loop):
                self.file(loop)

    def test_format_that_reads_up_to_the_end(self):
        # White space reads up to the next other character or the end (21.3.4.3).
        for form, count in (('"%d\\n", data', 0), ('"%d ", data', 0), ('"%d\\t", data', 0),
                            ('line, data', 0), ('"%d", data', 1), ('" %d", data', 1),
                            ('"%d\\n%d", data, n', 1)):
            with self.subTest(form=form):
                self.file(f'while (!$feof(fd)) begin void\'($fscanf(fd, {form}));'
                          ' $display(data); end', count)

    def test_read_for_the_next_round(self):
        for read in ('void\'($fgets(line, fd));', 'n = $fscanf(fd, "%d", data);'):
            for loop, count in (('$display(line, data); READ', 0),
                                ('$display(line, data); READ #1;', 0),
                                ('memory[0] = line[0] + data; READ memory[1]++;', 0),
                                ('READ', 0), ('READ READ', 0),
                                ('READ $display(line, data);', 1),
                                ('line = ""; data = 0; READ $display(line, data);', 1),
                                ('repeat (2) begin READ $display(line, data); end', 1)):
                with self.subTest(read=read, loop=loop):
                    self.file(f'{read} while (!$feof(fd)) begin {loop} end'.replace('READ', read),
                              count)

    def start(self, clock, process, count=0, declaration='logic clk;'):
        return self.lint(f'''module m;
  {declaration} int n; logic en;
  {clock}
  {process}
endmodule''', START, count)

    LOW = 'initial begin clk = 0; forever #5 clk = ~clk; end'

    def test_first_wait_can_see_the_edge(self):
        high = self.LOW.replace('= 0', "= 1'b1")
        for clock, process, edge, value in (
                (self.LOW, 'always @(negedge clk) n++;', 'negedge', 0),
                (self.LOW, 'initial begin n = 0; repeat (3) @(negedge clk); end', 'negedge', 0),
                (self.LOW, 'initial if (en) @(negedge clk) n = 1;', 'negedge', 0),
                (self.LOW, 'task step(); @(negedge clk); endtask initial step();', 'negedge', 0),
                ('initial clk = 0; always #5 clk = !clk;', 'always @(negedge clk) n++;',
                 'negedge', 0),
                (high, 'always @(posedge clk) n++;', 'posedge', 1)):
            with self.subTest(clock=clock, process=process):
                source, (item,) = self.start(clock, process, 1)
                self.assertEqual(item['evidence'], {'clock': 'clk', 'value': value, 'edge': edge})
                self.assertTrue(span(source, item['location']).startswith('clk = '))
                wait, declared = self.related(source, item)
                self.assertTrue(wait.startswith(f'{edge} clk'))
                self.assertTrue(declared.startswith('clk;'))

    def test_no_edge_at_the_start(self):
        for clock, process, declaration in (
                (self.LOW, 'always @(negedge clk) n++;', 'bit clk;'),
                (self.LOW, 'always @(negedge clk) n++;', 'logic clk = 0;'),
                ('always #5 clk = ~clk;', 'always @(negedge clk) n++;', 'logic clk = 0;'),
                (self.LOW, 'always @(posedge clk) n++;', 'logic clk;'),
                (self.LOW, 'initial begin #1; @(negedge clk); end', 'logic clk;'),
                (self.LOW, 'initial begin @(posedge clk); @(negedge clk); end', 'logic clk;'),
                ('initial begin #1 clk = 0; forever #5 clk = ~clk; end',
                 'always @(negedge clk) n++;', 'logic clk;'),
                ('initial clk = 0;', 'always @(negedge clk) n++;', 'logic clk;')):
            with self.subTest(clock=clock, process=process, declaration=declaration):
                self.start(clock, process, 0, declaration)


    def test_calls_are_followed_once(self):
        # Each function calls the next one twice, which makes 2 ** 40 call paths.
        chain = ' '.join(f'function void f{i}(); f{i + 1}(); f{i + 1}(); endfunction'
                         for i in range(40)) + ' function void f40(); endfunction'
        self.start(self.LOW, f'{chain} initial begin f0(); @(negedge clk); end', 1)
        self.start(self.LOW, f'{chain} initial begin f0(); #1; @(negedge clk); end')
        self.start(self.LOW, 'task automatic again(input int k); if (k > 0) again(k - 1);'
                   ' @(negedge clk); endtask initial again(3);', 1)


if __name__ == '__main__':
    unittest.main()
