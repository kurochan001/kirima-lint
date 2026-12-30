module tb;
  logic got, exp;
  function automatic bit change(ref logic x);
    x = 1'bx;
    return 1;
  endfunction
  initial begin
    if (!$isunknown({got,exp}) && change(got))
      if (got != exp) $error("mismatch");
  end
endmodule
