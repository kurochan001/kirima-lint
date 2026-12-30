module branch(input logic en, d, mask, output logic y);
  always_comb begin
    if (en) y = d;
    y = y ^ mask;
  end
endmodule
