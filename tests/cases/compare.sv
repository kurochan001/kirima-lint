module compare;
  task automatic check(input logic [7:0] got, exp);
    if (got != exp) $error("mismatch");
  endtask
endmodule
