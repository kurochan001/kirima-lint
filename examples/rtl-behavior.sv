// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
module rtl_behavior(input logic clk, rst_n, d, e, seed, sel,
                    input logic [7:0] flags, input logic [1:0] index,
                    output logic q, r, y, active, unknown_bit, selected);
  // 025: the update from d is overwritten.
  always_ff @(posedge clk) begin
    q <= d;
    q <= e;
  end

  // 026: the asynchronous branch loads a signal.
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) r <= seed;
    else r <= d;

  // 027: a change of e alone does not wake this process.
  always @(sel or d) y = sel ? d : e;

  // 028: bitwise complement of a vector in an if condition.
  always_comb begin
    if (~flags) active = 1'b1;
    else active = 1'b0;
  end

  // 029: logical equality cannot confirm an unknown bit.
  always_comb begin
    if (d == 1'bx) unknown_bit = 1'b1;
    else unknown_bit = 1'b0;
  end

  // 030: the index can only select bits 0 through 3.
  assign selected = flags[index];
endmodule
