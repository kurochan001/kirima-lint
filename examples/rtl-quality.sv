// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
module receiver(input logic start, stop, output logic accept);
  assign accept = start && !stop;
endmodule

module rtl_quality(input logic clk, other_clk, enable, rst_n, start, stop,
                   input logic [7:0] data,
                   output logic flag, valid, accept,
                   output logic [7:0] result);
  // 015: an enable transition can create an edge while clk is high.
  wire gated = clk & enable;
  always_ff @(posedge gated) flag <= start;

  // 016: the event is a rising edge but the reset branch tests for low.
  always_ff @(posedge clk or posedge rst_n)
    if (!rst_n) valid <= 1'b0;
    else valid <= start;

  // 017: review the relationship between clk and other_clk.
  logic [7:0] stage;
  always_ff @(posedge clk) stage <= data;
  always_ff @(posedge other_clk) result <= stage;

  // 018: the first two actual names are reversed relative to the ports.
  receiver u_rx(stop, start, accept);
endmodule
