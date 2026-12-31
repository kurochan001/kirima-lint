#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Lint four examples and their controls against a local UVM library without simulation."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]

REG = """  initial uvm_resource_db#(bit)::set("REG::dut.scratch", "NO_REG_TESTS", 1);
"""

HELPER = """  class example extends uvm_test;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    function void exclude(uvm_reg r, string name);
      uvm_resource_db#(bit)::set({"REG::", r.get_full_name()}, name, 1, this);
    endfunction
    function void configure(uvm_reg scratch);
      exclude(scratch, "NO_REG_TESTS");
    endfunction
  endclass
"""

QUEUE = """  class example extends uvm_test;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    byte unsigned pending[$], stimulus, observed;
    function void compare_result();
      byte unsigned want = pending.pop_front();
      if (observed != want) $error("mismatch");
    endfunction
    virtual task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      repeat (8) begin
        pending.push_back(stimulus);
        #1;
        if (pending.size() == 2) compare_result();
      end
      phase.drop_objection(this);
    endtask
  endclass
"""

ARB = """  class stream extends uvm_sequence#(uvm_sequence_item);
    virtual task body(); endtask
  endclass
  initial begin
    automatic stream bulk = new(), urgent = new();
    automatic uvm_sequencer#(uvm_sequence_item) sqr = new("sqr");
    sqr.set_arbitration(UVM_SEQ_ARB_FIFO);
    fork
      bulk.start(sqr, null, 100);
      urgent.start(sqr, null, 200);
    join
  end
"""

EXAMPLES = [
    ('exclusion', 'KL-UVM-022', REG, 'NO_REG_TESTS', 'NO_REG_ACCESS_TEST'),
    ('forwarding', 'KL-UVM-022', HELPER, 'NO_REG_TESTS', 'NO_REG_BIT_BASH_TEST'),
    ('pipeline', 'KL-UVM-023', QUEUE, 'phase.drop', '#1; compare_result(); phase.drop'),
    ('arbitration', 'KL-UVM-024', ARB, 'UVM_SEQ_ARB_FIFO', 'UVM_SEQ_ARB_STRICT_FIFO'),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--uvm-src', required=True, type=Path,
                        help='directory containing uvm_pkg.sv and the UVM include tree')
    parser.add_argument('--binary', type=Path, default=ROOT / 'build/kirima-lint')
    args = parser.parse_args()
    src = args.uvm_src.resolve(strict=True)
    package = (src / 'uvm_pkg.sv').resolve(strict=True)
    rules = sorted({rule for _, rule, *_ in EXAMPLES})
    checks = [arg for rule in rules for arg in ('--check', rule)]
    with TemporaryDirectory() as tmp:
        samples = []
        expected = Counter()
        for name, rule, source, before, after in EXAMPLES:
            expected[(name + '.sv', rule)] += 1
            for module, body in ((name, source), (name + '_control', source.replace(before, after))):
                path = Path(tmp) / (module + '.sv')
                path.write_text(f'module {module};\n  import uvm_pkg::*;\n{body}endmodule\n',
                                encoding='utf-8')
                samples.append(path.name)
        cmd = [args.binary.resolve(strict=True), '--profile', 'tb', *checks, '--format', 'json',
               '--timescale', '1ns/1ps', '--external-dir', src, '-I', src, '-D', 'UVM_NO_DPI',
               package, *samples]
        run = subprocess.run(cmd, cwd=tmp, capture_output=True, text=True, timeout=180)
        if run.returncode not in (0, 1):
            raise RuntimeError(f'lint failed ({run.returncode}): {run.stderr} {run.stdout[:600]}')
        report = json.loads(run.stdout)
    sites = {'project': [], 'external': []}
    for finding in report['findings']:
        if finding['ruleId'] in rules:
            loc = finding['location']
            sites[finding['scope']].append([loc['path'], finding['ruleId'], loc['line'], loc['column']])
    actual = Counter((path, rule) for path, rule, *_ in sites['project'])
    if not report['complete'] or actual != expected or sites['external']:
        raise ValueError(f'expected {expected} in project only, found {sites}')
    print(json.dumps({'inputs': samples, 'sites': sites}, indent=2))


if __name__ == '__main__':
    main()
