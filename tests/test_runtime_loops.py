# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Check arrays resized by foreach and one object stored by every iteration."""
import unittest

from harness import CliTestCase, ids
from test_editor import span

RESIZE, REUSE = 'KL-TB-026', 'KL-TB-028'


class RuntimeLoopsTest(CliTestCase):
    def findings(self, rule, source, count):
        path = self.write(source)
        self.assertEqual(ids(self.check(0, '--profile', 'tb', path)), [])
        result = self.check(0, '--profile', 'tb', '--check', rule, path)
        self.assertEqual(ids(result), [rule] * count)
        for f in result['findings']:
            self.assertEqual(f['severity'], 'advice')
        return [(span(source.encode(), f['location']), f['evidence'], f['relatedLocations'])
                for f in result['findings']]

    def resize(self, body, count=0):
        return self.findings(RESIZE, f"""module demo;
  int q[$], other[$], dyn[], nest[4][$];
  int aa[string];
  bit hit;
  initial begin
    {body}
  end
endmodule
""", count)

    def test_methods_that_change_the_visited_array(self):
        for call in ('q.delete(i)', 'q.delete()', 'q.push_back(1)', 'q.push_front(1)',
                     'q.insert(i, 1)', "void'(q.pop_front())", "void'(q.pop_back())"):
            with self.subTest(call=call):
                (text, evidence, related), = self.resize(f'foreach (q[i]) {call};', 1)
                self.assertIn(text, call)
                self.assertEqual(evidence['array'], 'q')
                self.assertEqual(call.split('.')[1].split('(')[0], evidence['method'])
                self.assertEqual(related[0]['line'], 6)
        self.resize('foreach (aa[k]) if (aa[k] == 0) aa.delete(k);', 1)
        self.resize('foreach (dyn[i]) if (i == 1) dyn.delete();', 1)

    def test_changes_that_do_not_leave_the_loop(self):
        self.resize('foreach (q[i]) if (q[i] == 2) begin q.delete(i); continue; end', 1)
        self.resize('foreach (q[i]) repeat (2) begin q.delete(i); break; end', 1)
        self.resize('foreach (q[i]) begin if (q[i] == 2) q.delete(i); else q.push_back(0); end', 2)
        self.resize('foreach (other[j]) foreach (q[i]) q.delete(i);', 1)

    def test_find_delete_and_leave(self):
        for body in ('foreach (q[i]) if (q[i] == 2) begin q.delete(i); break; end',
                     'foreach (q[i]) begin if (q[i] == 2) q.delete(i); break; end',
                     'foreach (q[i]) begin if (q[i] == 2) begin q.delete(i); hit = 1; end\n'
                     'if (hit) break; end',
                     'foreach (q[i]) if (q.pop_front() == 2) break;'):
            with self.subTest(body=body):
                self.resize(body)

    def test_find_delete_and_return(self):
        source = """module demo;
  int q[$];
  function void drop(int value);
    foreach (q[i]) if (q[i] == value) begin q.delete(i); LEAVE end
  endfunction
  initial drop(2);
endmodule
"""
        self.findings(RESIZE, source.replace('LEAVE', 'return;'), 0)
        self.findings(RESIZE, source.replace('LEAVE', ''), 1)

    def test_other_arrays_and_times(self):
        for body in ('foreach (q[i]) other.push_back(q[i]);',
                     'foreach (nest[i]) nest[i].delete();',
                     'foreach (q[i]) hit = q.size() > 1; q.delete();',
                     'foreach (q[i]) if (q[i] == 2) other.push_back(i); '
                     'foreach (other[i]) q.delete(other[i]);',
                     'foreach (q[i]) fork q.delete(0); join_none',
                     'for (int i = q.size() - 1; i >= 0; i--) if (q[i] == 2) q.delete(i);'):
            with self.subTest(body=body):
                self.resize(body)

    def test_class_members(self):
        source = """module demo;
  class store;
    int q[$];
    function void prune(store peer);
      foreach (q[i]) CALL;
    endfunction
  endclass
  store s = new;
  initial s.prune(s);
endmodule
"""
        self.findings(RESIZE, source.replace('CALL', 'this.q.delete(i)'), 1)
        self.findings(RESIZE, source.replace('CALL', 'peer.q.delete(i)'), 0)
        other = source.replace('(q[i])', '(peer.q[i])')
        self.findings(RESIZE, other.replace('CALL', 'peer.q.delete(i)'), 1)
        self.findings(RESIZE, other.replace('CALL', 'q.delete(i)'), 0)

    def reuse(self, body, count=0, setup='automatic item tr = new();'):
        return self.findings(REUSE, f"""module demo;
  class item; rand bit [7:0] data; int id; endclass
  mailbox #(item) box = new();
  item q[$], spare;
  bit clk;
  function automatic void look(item t); $display("%0d", t.id); endfunction
  task automatic drive(item t); #1 $display("%0d", t.id); endtask
  initial begin
    {setup}
    {body}
  end
endmodule
""", count)

    def test_same_object_in_every_entry(self):
        rand = 'if (!tr.randomize()) $fatal(1);'
        for call, container in (('q.push_back(tr)', 'q'), ('q.push_front(tr)', 'q'),
                                ('box.put(tr)', 'box'), ("void'(box.try_put(tr))", 'box')):
            with self.subTest(call=call):
                (text, evidence, related), = self.reuse(f'repeat (4) begin {rand} {call}; end', 1)
                self.assertIn(text, call)
                self.assertEqual(evidence, dict(handle='tr', container=container,
                                                method=text.split('.')[1].split('(')[0]))
                self.assertEqual([r['line'] for r in related], [9, 10])
        for loop in ('for (int i = 0; i < 4; i++)', 'while (q.size() < 4)', 'foreach (q[i])'):
            with self.subTest(loop=loop):
                self.reuse(f'{loop} begin tr.id = 1; {rand} q.push_back(tr); end', 1)
        self.reuse('repeat (4) begin if (!tr.randomize() with { data > 3; }) $fatal(1); '
                   'q.push_back(tr); end', 1)
        self.reuse(f'tr = new(); repeat (4) begin {rand} q.push_back(tr); end', 1,
                   setup='automatic item tr;')
        self.reuse(f'repeat (2) begin tr = new(); repeat (2) begin {rand} q.push_back(tr); end end',
                   1)

    def test_separate_objects_or_finished_consumers(self):
        rand = 'if (!tr.randomize()) $fatal(1);'
        for body in (f'repeat (4) begin tr = new(); {rand} q.push_back(tr); end',
                     f'repeat (4) begin automatic item c; {rand} c = new tr; q.push_back(c); end',
                     f'repeat (4) begin {rand} box.put(tr); #10; end',
                     f'repeat (4) begin {rand} box.put(tr); @(posedge clk); end',
                     f'repeat (4) begin {rand} box.put(tr); wait (box.num() == 0); end',
                     f'repeat (4) begin {rand} box.put(tr); drive(tr); end',
                     f'repeat (4) begin {rand} look(tr); q.push_back(tr); end',
                     f'while (1) begin {rand} if (tr.data > 3) begin q.push_back(tr); break; end end',
                     f'{rand} q.push_back(tr);',
                     'repeat (4) q.push_back(tr);',
                     f'repeat (4) {rand} q.push_back(tr);',
                     f'if (clk) tr = spare; repeat (4) begin {rand} q.push_back(tr); end'):
            with self.subTest(body=body):
                self.reuse(body)
        self.reuse(f'repeat (4) begin {rand} q.push_back(tr); end',
                   setup='automatic item tr = spare;')


if __name__ == '__main__':
    unittest.main()
