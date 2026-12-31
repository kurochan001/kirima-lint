# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check file input fallbacks and error reporting at test termination."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

PATH, FINISH = 'KL-TB-019', 'KL-TB-020'
LOOKUP = '$value$plusargs("FILE=%s", path)'
READ = '$readmemh(path, mem);'
PREFIX = """module demo;
  string path;
  string other;
  int fd;
  logic [7:0] mem[0:15];
  initial begin
"""
SUFFIX = """
  end
endmodule
"""


class SeriesTbTest(CliTestCase):
    def inspect(self, body, rule=None, prefix=PREFIX):
        source = prefix + body + SUFFIX
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', PATH, '--check', FINISH, path)
        self.assertEqual(ids(result), [rule] if rule else [])
        if rule:
            f, = result['findings']
            self.assertEqual(f['severity'], 'advice')
            self.assertEqual(len(f['relatedLocations']), 1)
            self.assertEqual(span(source.encode(), f['location']),
                             LOOKUP if rule == PATH else '$finish(0)')
            return f['evidence']

    def test_file_consumers(self):
        for consumer in [READ, '$readmemb(path, mem);', 'fd = $fopen(path, "r");']:
            with self.subTest(consumer=consumer):
                e = self.inspect(f"void'({LOOKUP}); {consumer}", PATH)
                self.assertEqual(e['variable'], 'path')
                self.assertIn(e['consumer'], consumer)

    def test_default_check_overwrite_or_different_variable(self):
        ignore = f"void'({LOOKUP}); "
        for body in (ignore + '$readmemh(other, mem);',
                     ignore + 'path = "other.hex"; ' + READ,
                     ignore + 'if (path == "") $fatal; ' + READ,
                     'path = "default.hex"; ' + ignore + READ,
                     f'if (!{LOOKUP}) $fatal; ' + READ,
                     f'if ({LOOKUP}) ' + READ,
                     ignore + '$display("%s", path);',
                     'fork ' + ignore + READ + ' join'):
            with self.subTest(body=body):
                self.inspect(body)
        self.inspect(ignore + READ, prefix=PREFIX.replace('string path;', 'string path = "in";'))

    def test_defaults_outside_inner_list(self):
        use = f"void'({LOOKUP}); {READ}"
        self.inspect(f'if (fd != 0) begin {use} end', PATH)
        self.inspect(f'path = "in"; if (fd != 0) begin {use} end')
        self.inspect(f'if (fd != 0) path = "a"; else path = "b"; {use}')

    def test_finish_after_error(self):
        e = self.inspect('if (!fd) begin $error("mismatch"); $finish(0); end', FINISH)
        self.assertEqual(e, dict(report='$error', termination='$finish'))
        self.inspect('$error("bad"); $finish(0);', FINISH)

    def test_other_terminations(self):
        for body in ('$display("PASS"); $finish;', '$warning("warn"); $finish;',
                     '$error("bad"); $fatal(1);', 'if (fd != 0) $error("bad"); else $finish;',
                     '$error("bad"); fd = 1; $finish;', 'fork $error("bad"); $finish; join'):
            with self.subTest(body=body):
                self.inspect(body)


if __name__ == '__main__':
    unittest.main()
