module shadow;
  class item;
    rand bit [7:0] addr;
  endclass
  initial begin
    automatic item tr = new();
    automatic bit [7:0] addr = 8'h42;
    if (!tr.randomize() with { addr == addr; }) $fatal(1, "failed");
  end
endmodule
