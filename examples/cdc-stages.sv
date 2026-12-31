// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
module cdc_stages(input logic src_clk, dst_clk, d, e, en,
                  output logic copy_a, copy_b, filtered, half_cycle, combined);
  logic req, ok, shared_ff, raw, rising, first;
  always_ff @(posedge src_clk) begin
    req <= d;
    ok  <= e;
  end

  // 021: two independent receivers of the same first stage.
  always_ff @(posedge dst_clk) begin
    shared_ff <= req;
    copy_a <= shared_ff;
    copy_b <= shared_ff;
  end

  // 022: the next register samples the result of a logic gate.
  always_ff @(posedge dst_clk) begin
    raw <= req;
    filtered <= raw & en;
  end

  // 023: the available settling time depends on the high phase.
  always_ff @(posedge dst_clk) rising <= ok;
  always_ff @(negedge dst_clk) half_cycle <= rising;

  // 024: a change of both inputs can create a transient pulse.
  wire both = req && ok;
  always_ff @(posedge dst_clk) begin
    first <= both;
    combined <= first;
  end
endmodule
