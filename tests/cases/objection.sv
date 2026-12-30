package uvm_pkg;
  class uvm_object;
  endclass
  class uvm_phase;
    function void raise_objection(uvm_object obj, string desc="", int count=1);
    endfunction
    function void drop_objection(uvm_object obj, string desc="", int count=1);
    endfunction
  endclass
  class uvm_component extends uvm_object;
    virtual task run_phase(uvm_phase phase);
    endtask
  endclass
endpackage
module test;
  import uvm_pkg::*;
  class driver extends uvm_component;
    bit stop_now;
    virtual task run_phase(uvm_phase phase);
      phase.raise_objection(this);
      if (stop_now) return;
      phase.drop_objection(this);
    endtask
  endclass
endmodule
