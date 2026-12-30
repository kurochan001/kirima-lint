// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Requires Accellera UVM. The evaluator binds this module in a temporary archive.
module kl_path_probe;
  import uvm_pkg::*;
  class probe_driver extends uvm_component;
    bit stop_now;
    function new(string name, uvm_component parent);
      super.new(name, parent);
    endfunction
    virtual task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      if (stop_now) return;
      phase.drop_objection(this);
    endtask
  endclass

  logic clk, other, d, rst_n;
  logic a, b, valid, y;
  pipeline u_pipe(.clk, .other, .d, .q(a));
  branch u_guard(.en(other), .d, .mask(rst_n), .y);
  registers u_regs(.clk, .rst_n, .d, .q(b), .valid);
endmodule
