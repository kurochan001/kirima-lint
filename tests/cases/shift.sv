module shift(input logic signed [15:0] sample, output logic [7:0] out);
  assign out = sample[7:0] >>> 1;
endmodule
