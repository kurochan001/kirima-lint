module registers(input logic clk, rst_n, d, output logic q, valid);
  always_ff @(posedge clk or negedge rst_n) begin
    if (!rst_n) valid <= 1'b0;
    else begin
      q <= d;
      valid <= 1'b1;
    end
  end
endmodule
