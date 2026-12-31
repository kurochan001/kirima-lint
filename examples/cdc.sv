// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
module cdc_example(input logic src_clk, dst_clk, request, permit,
                   input logic [7:0] data,
                   output logic [7:0] word_out,
                   output logic disagree, accept);
  // 017: does the destination sample all eight bits of the same word?
  logic [7:0] word_in;
  always_ff @(posedge src_clk) word_in <= data;
  always_ff @(posedge dst_clk) word_out <= word_in;

  logic req, ok;
  always_ff @(posedge src_clk) begin
    req <= request;
    ok  <= permit;
  end

  logic a1, a2, b1, b2, c1, c2;
  always_ff @(posedge dst_clk) begin
    a1 <= req;
    a2 <= a1;
    b1 <= req;
    b2 <= b1;
    c1 <= ok;
    c2 <= c1;
  end

  // 019: one source, two independent samplers. Can a2 and b2 differ?
  assign disagree = a2 ^ b2;
  // 020: two sources. Can a new request meet an old permit?
  assign accept = a2 && c2;
endmodule
