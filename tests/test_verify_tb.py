# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""File descriptors and fixed-layout object streams."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

OPEN, STREAM = 'KL-TB-022', 'KL-TB-025'
ASSIGN = 'fd = $fopen("run.log", "w");'
WRITE = '$fdisplay(fd, "ready");'
CLASS = """module demo;
  class packet;
    bit [7:0] data;
  endclass
  packet p[3];
  bit [23:0] word;
"""
PACK = """  initial begin
    p[0] = new;
    p[1] = null;
    p[2] = new;
    word = {>>{p}};
  end
endmodule
"""


class VerifyTbTest(CliTestCase):
    def check_case(self, source, check, hit=True):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        report = self.check(0, '--profile', 'tb', '--check', check, path)
        self.assertEqual(ids(report), [check] if hit else [])
        if hit:
            f, = report['findings']
            self.assertTrue(f['relatedLocations'])
            self.assertEqual(f['severity'], 'advice')
            return f['evidence'], span(source.encode(), f['location'])

    def files(self, body, hit=True):
        return self.check_case('module m; int fd, n; string s; initial begin ' + body +
                               ' end endmodule', OPEN, hit)

    def test_descriptor_argument(self):
        for use in [WRITE, '$fwrite(fd, "hi");', 'n = $fgetc(fd);',
                    'n = $fgets(s, fd);', 'n = $fscanf(fd, "%s", s);']:
            with self.subTest(use=use):
                ev, text = self.files(ASSIGN + use)
                self.assertEqual(text, '$fopen("run.log", "w")')
                self.assertEqual(ev['variable'], 'fd')
                self.assertIn(ev['consumer'], use)
        self.files('fd = $fopen("log");' + WRITE + WRITE)
        self.files('automatic int handle = $fopen("log", "w"); $fwrite(handle, "a");')

    def test_descriptor_controls(self):
        for use in ['if (fd == 0) $fatal;' + WRITE, 'if (fd != 0)' + WRITE,
                    'assert (fd != 0);' + WRITE, '$fclose(fd);',
                    '$display("%d", fd);', '$fdisplay(n, "%d", fd);',
                    'fd = n;' + WRITE, 'fork ' + WRITE + ' join']:
            with self.subTest(use=use):
                self.files(ASSIGN + use, False)
        self.files('fork ' + ASSIGN + WRITE + ' join', False)

    def test_recorder(self):
        code = """module m;
          class log_file;
            int fd;
            function new(); %s endfunction
            function void log(); %s endfunction
          endclass
        endmodule"""
        self.check_case(code % (ASSIGN, WRITE), OPEN)
        self.check_case(code % (ASSIGN + 'if (!fd) $fatal;', WRITE), OPEN, False)
        self.check_case(code % (ASSIGN, 'if (fd != 0)' + WRITE), OPEN, False)

        second = 'function void dump(); $fwrite(fd, "ok"); endfunction'
        self.check_case(code.replace('endclass', second + ' endclass') % (ASSIGN, WRITE), OPEN)

    def test_helper_can_change_enclosing_state(self):
        check = 'task automatic validate(); if (!fd) $fatal; endtask'
        self.check_case('module m; int fd; ' + check + ' initial begin ' + ASSIGN +
                        ' validate(); ' + WRITE + ' end endmodule', OPEN, False)
        fill = 'task automatic fill(); p[1] = new; endtask\n'
        for body in ['p[0] = new; fill();', 'fill(); p[0] = new;', 'p[0] = new; p[1] = null; fill();']:
            with self.subTest(body=body):
                self.check_case(CLASS + fill + PACK.replace('p[0] = new;\n    p[1] = null;', body),
                                STREAM, False)

    def test_initializer_can_fill_a_slot(self):
        code = CLASS.replace('endclass', 'function new(int i=0); endfunction endclass')
        code += 'function automatic int fill(); p[1] = new; return 1; endfunction\n'
        body = PACK.replace('p[1] = null;', '')
        self.check_case(code + body, STREAM)
        self.check_case(code + body.replace('p[0] = new;', 'p[0] = new(fill());'), STREAM, False)
        self.check_case(code + 'int init = fill();\n' + body, STREAM, False)

    def test_empty_slot(self):
        for expr in ['{>>{p}}', '{<<8{p}}', '{>>{p with [0:2]}}']:
            with self.subTest(expr=expr):
                ev, text = self.check_case(CLASS + PACK.replace('{>>{p}}', expr), STREAM)
                self.assertEqual(text, 'p')
                self.assertEqual((ev['streamWidth'], ev['targetWidth']), (16, 24))
                self.assertEqual(ev['missingIndex'], 1)
        self.check_case(CLASS + PACK.replace('p[1] = null;', ''), STREAM)

    def test_compact_or_unknown_layout(self):
        self.check_case(CLASS + PACK.replace('= null;', '= new;'), STREAM, False)
        self.check_case(CLASS.replace('23:0', '15:0') + PACK, STREAM, False)
        self.check_case(CLASS.replace('23:0', '7:0') +
                        PACK.replace('{>>{p}}', '{>>{p with [2:2]}}'), STREAM, False)
        self.check_case(CLASS + PACK.replace('p[1] = null;', 'if ($test$plusargs("all")) p[1] = new;'),
                        STREAM, False)
        self.check_case(CLASS + PACK.replace('p[1] = null;', 'p[1] = p[0];'), STREAM, False)
        self.check_case(CLASS.replace('bit [7:0] data;', 'byte data[$];') + PACK, STREAM, False)

    def test_two_handles(self):
        code = CLASS.replace('packet p[3];', 'packet a, b;').replace('23:0', '15:0')
        code += 'initial begin a = new; b = null; word = {>>{a,b}}; end endmodule'
        self.check_case(code, STREAM)
        self.check_case(code.replace('b = null;', 'b = new;'), STREAM, False)


if __name__ == '__main__':
    unittest.main()
