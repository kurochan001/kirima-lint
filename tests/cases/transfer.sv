module pipeline(input logic clk, other, d, output logic q);
  logic stage;
  always @(posedge clk) stage = d;
  always @(posedge clk) q <= stage;
endmodule
