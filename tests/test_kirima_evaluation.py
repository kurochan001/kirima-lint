# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Exercise the evaluation driver with local libraries and a version-specific control."""
import json
import subprocess
import sys
import unittest

from harness import CLI, ROOT, CliTestCase


class KirimaEvaluationTest(CliTestCase):
    def test_separate_retry_and_included_helper(self):
        package = """package uvm_pkg;
  function automatic bit uvm_is_match(string expr, string str);
    return expr == str;
  endfunction
endpackage
"""
        for lib in ('2020.3.2', '2020.3.2-kirima-1-fix'):
            self.write(package, f'suite/third_party/uvm/{lib}/src/uvm_pkg.sv')
        self.write("""module control; endmodule
`ifndef KIRIMA_UVM_FIX_ALL
  `ifndef ABSTRACT_OFFICIAL
    module unbound; MissingType x; endmodule
  `endif
`endif
""", "kirima/checks/abstract_controls.sv")
        activity = """module sample;
  import uvm_pkg::*;
  initial $display("%b", uvm_is_match("a+b", "abc"));
endmodule
"""
        self.write(activity, 'kirima/checks/pattern_controls.sv')
        self.write('localparam string PATTERN = "a+b";', 'suite/tests/uF/inc/pattern.svh')
        self.write("""/*
:files: inc/pattern.svh
*/
module included;
  import uvm_pkg::*;
  `include "pattern.svh"
  initial $display("%b", uvm_is_match(PATTERN, "abc"));
endmodule
""", 'suite/tests/uF/test_hit.sv')
        self.write('module empty; endmodule', 'suite/tests/uF/test_skip.sv')
        cmd = [sys.executable, ROOT / 'tools/evaluate_uvm.py', 'suite',
               '--kirima-uvm', 'kirima', '--binary', CLI]
        run = subprocess.run(cmd, cwd=self.work, capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stderr)
        result = json.loads(run.stdout)
        self.assertEqual((result['scanned'], result['selected'], result['controls']), (2, 1, 2))
        official = result['libraries']['2020.3.2']
        fix = result['libraries']['2020.3.2-kirima-1-fix']
        self.assertEqual(official['controls']['completeFiles'], 1)
        self.assertEqual(len(official['controls']['incomplete']), 1)
        self.assertEqual(official['officialVariants']['completeFiles'], 1)
        self.assertEqual(official['officialVariants']['sites'], [])
        self.assertEqual(fix['controls']['completeFiles'], 2)
        self.assertNotIn('officialVariants', fix)
        for library in (official, fix):
            for group in ('controls', 'suite'):
                self.assertEqual(library[group]['uniqueSitesByRule'], {'KL-UVM-012': 1})


if __name__ == '__main__':
    unittest.main()
