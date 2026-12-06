// Generic inferred memories for L3D (BSRAM or distributed RAM, chosen by the synthesis tool).
// Read data is registered (one clock of latency) unless stated otherwise.

// simple dual port: one write port, one read port
module l3d_ram_sdp #(parameter AW = 10, parameter DW = 32, parameter INIT = "") (
    input  wire          clk,
    input  wire          we,
    input  wire [AW-1:0] waddr,
    input  wire [DW-1:0] wdata,
    input  wire          re,
    input  wire [AW-1:0] raddr,
    output reg  [DW-1:0] rdata
);
    reg [DW-1:0] mem [0:(1<<AW)-1];
    integer i;
    initial begin
        if (INIT != "") $readmemh(INIT, mem);
`ifndef SYNTHESIS
        else for (i = 0; i < (1<<AW); i = i + 1) mem[i] = {DW{1'b0}};
`endif
    end
    always @(posedge clk) begin
        if (we) mem[waddr] <= wdata;
        if (re) rdata <= mem[raddr];
    end
endmodule

// dual port: port A read/write, port B read/write (independent addresses)
module l3d_ram_tdp #(parameter AW = 10, parameter DW = 8) (
    input  wire          clk,
    input  wire          a_en,
    input  wire          a_we,
    input  wire [AW-1:0] a_addr,
    input  wire [DW-1:0] a_wdata,
    output reg  [DW-1:0] a_rdata,
    input  wire          b_en,
    input  wire          b_we,
    input  wire [AW-1:0] b_addr,
    input  wire [DW-1:0] b_wdata,
    output reg  [DW-1:0] b_rdata
);
    reg [DW-1:0] mem [0:(1<<AW)-1];
`ifndef SYNTHESIS
    integer i;
    initial for (i = 0; i < (1<<AW); i = i + 1) mem[i] = {DW{1'b0}};
`endif
    always @(posedge clk) if (a_en) begin
        if (a_we) mem[a_addr] <= a_wdata;
        a_rdata <= mem[a_addr];
    end
    always @(posedge clk) if (b_en) begin
        if (b_we) mem[b_addr] <= b_wdata;
        b_rdata <= mem[b_addr];
    end
endmodule

// ROM with two read ports
module l3d_rom2 #(parameter AW = 10, parameter DW = 16, parameter INIT = "") (
    input  wire          clk,
    input  wire          re,
    input  wire [AW-1:0] addr_a,
    input  wire [AW-1:0] addr_b,
    output reg  [DW-1:0] data_a,
    output reg  [DW-1:0] data_b
);
    reg [DW-1:0] mem [0:(1<<AW)-1];
    initial $readmemh(INIT, mem);
    always @(posedge clk) if (re) begin
        data_a <= mem[addr_a];
        data_b <= mem[addr_b];
    end
endmodule

// ROM with one read port
module l3d_rom #(parameter AW = 10, parameter DW = 16, parameter INIT = "") (
    input  wire          clk,
    input  wire          re,
    input  wire [AW-1:0] addr,
    output reg  [DW-1:0] data
);
    reg [DW-1:0] mem [0:(1<<AW)-1];
    initial $readmemh(INIT, mem);
    always @(posedge clk) if (re) data <= mem[addr];
endmodule

// single port with read-first behaviour on writes
module l3d_ram_sp #(parameter AW = 10, parameter DW = 24) (
    input  wire          clk,
    input  wire          en,
    input  wire          we,
    input  wire [AW-1:0] addr,
    input  wire [DW-1:0] wdata,
    output reg  [DW-1:0] rdata
);
    reg [DW-1:0] mem [0:(1<<AW)-1];
`ifndef SYNTHESIS
    integer i;
    initial for (i = 0; i < (1<<AW); i = i + 1) mem[i] = {DW{1'b0}};
`endif
    always @(posedge clk) if (en) begin
        if (we) mem[addr] <= wdata;
        rdata <= mem[addr];
    end
endmodule
