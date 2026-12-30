module stimulus;
  class item;
    rand bit [7:0] data;
  endclass
  initial begin
    automatic item tr = new();
    assert (tr.randomize());
  end
endmodule
