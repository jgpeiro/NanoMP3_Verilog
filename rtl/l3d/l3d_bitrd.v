// Bit reader over the reservoir ring (4 KB = 1024 words, 32 768 bits).
// Keeps three consecutive words; peek returns the next 32 bits (MSB = next bit) whenever ok = 1.
// The caller may consume 0..32 bits per clock while ok. Words come from a RAM port that is
// requested (req) and granted (gnt); read data arrives one clock after the grant.
// Reservoir words hold stream byte 4k in bits 7:0 (little-endian bus), so bytes are swapped here.
module l3d_bitrd (
    input  wire        clk,
    input  wire        rst,
    input  wire        load,
    input  wire [14:0] load_pos,
    input  wire        consume,
    input  wire [5:0]  n,
    output wire        ok,
    output wire [31:0] peek,
    output wire [14:0] pos,
    output wire        req,
    output wire [9:0]  req_addr,
    input  wire        gnt,
    input  wire [31:0] rdata
);
    reg [31:0] w0, w1, w2;
    reg        v0, v1, v2;
    reg [9:0]  base;
    reg [4:0]  off;
    reg        inflight, arrive;
    reg [9:0]  faddr;

    assign ok = v0 & v1;
    wire [63:0] win = {w0, w1};
    wire [63:0] sh = win << off;
    assign peek = sh[63:32];
    assign pos = {base, off};

    wire [1:0] need = !v0 ? 2'd0 : (!v1 ? 2'd1 : 2'd2);
    assign req = !inflight && !(v0 && v1 && v2) && !load;
    assign req_addr = base + {8'd0, need};

    wire [31:0] rswap = {rdata[7:0], rdata[15:8], rdata[23:16], rdata[31:24]};
    wire [9:0]  ridx = faddr - base;

    reg [31:0] nw0, nw1, nw2;
    reg nv0, nv1, nv2;
    reg [9:0] nbase;
    reg [4:0] noff;
    reg [5:0] sum;
    always @(*) begin
        nw0 = w0; nw1 = w1; nw2 = w2; nv0 = v0; nv1 = v1; nv2 = v2; nbase = base; noff = off;
        if (arrive) begin
            if (ridx == 10'd0) begin nw0 = rswap; nv0 = 1'b1; end
            else if (ridx == 10'd1) begin nw1 = rswap; nv1 = 1'b1; end
            else if (ridx == 10'd2) begin nw2 = rswap; nv2 = 1'b1; end
        end
        sum = {1'b0, off} + n;
        if (consume && ok) begin
            if (sum[5]) begin
                nw0 = nw1; nw1 = nw2; nv0 = nv1; nv1 = nv2; nv2 = 1'b0;
                nbase = base + 10'd1;
            end
            noff = sum[4:0];
        end
    end

    always @(posedge clk) begin
        if (rst) begin
            v0 <= 1'b0; v1 <= 1'b0; v2 <= 1'b0; base <= 10'd0; off <= 5'd0;
            inflight <= 1'b0; arrive <= 1'b0; faddr <= 10'd0;
        end else if (load) begin
            v0 <= 1'b0; v1 <= 1'b0; v2 <= 1'b0;
            base <= load_pos[14:5]; off <= load_pos[4:0];
            inflight <= 1'b0; arrive <= 1'b0;
        end else begin
            w0 <= nw0; w1 <= nw1; w2 <= nw2; v0 <= nv0; v1 <= nv1; v2 <= nv2;
            base <= nbase; off <= noff;
            arrive <= 1'b0;
            if (arrive) inflight <= 1'b0;
            if (req && gnt) begin
                inflight <= 1'b1; arrive <= 1'b1; faddr <= req_addr;
            end
        end
    end
endmodule
