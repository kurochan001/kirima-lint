module samples;
  int unsigned x, y;
  covergroup pairs;
    a: coverpoint x;
    b: coverpoint y;
    xy: cross a, b;
  endgroup

  pairs cg;
  initial begin
    cg = new;
    repeat (8) begin
      x = $urandom_range(3);
      y = $urandom_range(3);
      cg.sample();
    end
  end
endmodule
