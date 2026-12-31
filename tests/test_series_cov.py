# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Construction order and lifetime of embedded covergroups."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

COPY, LATE = 'KL-COV-009', 'KL-COV-010'
COPIED = """module demo;
  class monitor;
    int data;
    covergroup cg;
      cp: coverpoint data;
    endgroup
    function new();
      cg = new;
    endfunction
  endclass
  monitor a, b;
  initial begin
    a = new;
    b = new a;
    b.cg.sample();
  end
endmodule
"""
ORDER = """module demo;
  class monitor;
    const int limit;
    int data;
    covergroup cg;
      cp: coverpoint data { bins upper = {limit}; }
    endgroup
    function new();
      cg = new;
      limit = 7;
    endfunction
  endclass
  monitor a;
  initial a = new;
endmodule
"""


class SeriesCoverageTest(CliTestCase):
    def inspect(self, source, expected=None):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        args = ('--check', COPY, '--check', LATE)
        result = self.check(0, '--profile', 'tb', *args, path)
        self.assertEqual(ids(result), [expected] if expected else [])
        if expected:
            finding, = result['findings']
            self.assertEqual(finding['severity'], 'advice')
            other = LATE if expected == COPY else COPY
            self.assertEqual(ids(self.check(0, '--profile', 'tb', '--check', other, path)), [])
            return span(source.encode(), finding['location']), finding

    def test_uses_after_copy(self):
        for method in ('sample()', 'start()', 'stop()', 'set_inst_name("copy")',
                       'get_inst_coverage()'):
            with self.subTest(method=method):
                use = 'b.cg.' + method
                statement = '$display("%f", ' + use + ')' if method.startswith('get') else use
                site, f = self.inspect(COPIED.replace('b.cg.sample()', statement), COPY)
                self.assertEqual(site, use)
                self.assertEqual(f['evidence'], dict(object='b', covergroup='cg',
                                                     method=method.split('(')[0]))
                copy, = f['relatedLocations']
                self.assertEqual(copy['line'], 14)

    def test_automatic_copy(self):
        source = COPIED.replace('monitor a, b;', 'monitor a;').replace(
            'a = new;\n    b = new a;', 'automatic monitor b = new a;').replace(
            'monitor a;', 'monitor a = new;')
        self.inspect(source, COPY)

    def test_copy_boundaries(self):
        for operation in ('a.cg.sample();', 'if (b.cg != null) b.cg.sample();',
                          '$display("%b", b.cg == null);', '$display("%f", b.cg.get_coverage());',
                          'b = new; b.cg.sample();', '#1 b.cg.sample();'):
            with self.subTest(operation=operation):
                self.inspect(COPIED.replace('b.cg.sample();', operation))
        self.inspect(COPIED.replace('new a;', 'new;'))
        self.inspect(COPIED.replace('new a;', 'a;'))
        self.inspect(COPIED.replace('    b = new a;\n    b.cg.sample();',
                                    '    fork b = new a; b.cg.sample(); join'))

    def test_standalone_group_handle(self):
        src = COPIED.replace('  class monitor;\n', '').replace(
            '    function new();', '  class monitor;\n    cg h;\n    function new();')
        self.inspect(src.replace('cg = new;', 'h = new;').replace('b.cg.', 'b.h.'))

    def test_late_initializer(self):
        for name in ('limit', 'this.limit'):
            with self.subTest(name=name):
                source = ORDER.replace('limit = 7;', name + ' = 7;')
                if name.startswith('this'):
                    source = source.replace('cg = new;', 'this.cg = new;')
                    source = source.replace('{limit}', '{[1:this.limit]}')
                site, f = self.inspect(source, LATE)
                self.assertEqual(site, name)
                self.assertEqual(f['evidence'], dict(covergroup='cg', bin='upper',
                                                     constant='limit'))
                self.assertCountEqual([loc['line'] for loc in f['relatedLocations']], [6, 9])

    def test_initialization_order_and_use(self):
        self.inspect(ORDER.replace('cg = new;\n      limit = 7;', 'limit = 7;\n      cg = new;'))
        self.inspect(ORDER.replace('{limit}', '{5} iff (limit != 0)'))
        self.inspect(ORDER.replace('coverpoint data { bins upper = {limit}; }',
                                   'coverpoint limit;'))
        self.inspect(ORDER.replace('const int limit;', 'const int limit = 7;')
                     .replace('limit = 7;\n    endfunction', 'data = 7;\n    endfunction'))
        self.inspect(ORDER.replace('const int limit;', 'const int limit; const int other;')
                     .replace('cg = new;', 'other = 2; cg = new;')
                     .replace('{limit}', '{other}'))


if __name__ == '__main__':
    unittest.main()
