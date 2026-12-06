// SYS: identification, control, 32-bit cycle counter, millisecond timer, interrupt status,
// audio clock monitors and the bus-error register. Register map: design document, Table 23.
module sys #(parameter [31:0] VERSION = 32'h2026_1206, parameter integer CLK_HZ = 54000000) (
    input  wire        clk,
    input  wire        rst,
    input  wire        valid,
    input  wire [7:0]  addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    output reg         swreset,
    input  wire [15:0] irq_src,
    input  wire        buserr,
    input  wire [31:0] buserr_addr,
    input  wire        mclk44,          // audio master clocks (pins 11 and 13), any frequency
    input  wire        mclk48
);
    reg [31:0] cyc;
    reg [31:0] ms, irq_mask, berr;
    reg [31:0] mdiv;
    reg [15:0] cnt44, cnt48, mon44, mon48;

    // divide each audio clock by 8 in its own domain, then count the toggles here
    reg [2:0] d44 = 3'd0, d48 = 3'd0;
    always @(posedge mclk44) d44 <= d44 + 3'd1;
    always @(posedge mclk48) d48 <= d48 + 3'd1;
    reg [2:0] s44, s48;
    always @(posedge clk) begin
        s44 <= {s44[1:0], d44[2]};
        s48 <= {s48[1:0], d48[2]};
    end

    wire go = valid && !ready;
    always @(posedge clk) begin
        ready <= 1'b0;
        swreset <= 1'b0;
        if (rst) begin
            cyc <= 32'd0; ms <= 32'd0; mdiv <= 32'd0; irq_mask <= 32'd0; berr <= 32'd0;
            cnt44 <= 16'd0; cnt48 <= 16'd0; mon44 <= 16'd0; mon48 <= 16'd0;
        end else begin
            cyc <= cyc + 32'd1;
            if (s44[2] != s44[1]) cnt44 <= cnt44 + 16'd1;
            if (s48[2] != s48[1]) cnt48 <= cnt48 + 16'd1;
            if (mdiv == CLK_HZ / 1000 - 1) begin
                mdiv <= 32'd0; ms <= ms + 32'd1;
                mon44 <= {cnt44[13:0], 2'b00};    // toggles of f/8 per ms -> edges/ms (kHz) = toggles * 4
                mon48 <= {cnt48[13:0], 2'b00};
                cnt44 <= 16'd0; cnt48 <= 16'd0;
            end else mdiv <= mdiv + 32'd1;
            if (buserr) berr <= buserr_addr;
            if (go) begin
                ready <= 1'b1;
                case (addr)
                8'h00: rdata <= 32'h4E4D5033;                  // "NMP3"
                8'h04: rdata <= VERSION;
                8'h08: begin rdata <= 32'd0; if (|wstrb && wdata[0]) swreset <= 1'b1; end
                8'h0C: rdata <= cyc;
                8'h10: rdata <= 32'd0;                          // CYCLE_HI: not implemented
                8'h14: rdata <= ms;
                8'h18: rdata <= {16'd0, irq_src};
                8'h1C: begin rdata <= irq_mask; if (|wstrb) irq_mask <= wdata; end
                8'h20: rdata <= {16'd0, mon44};
                8'h24: rdata <= {16'd0, mon48};
                8'h28: rdata <= berr;
                8'h2C: rdata <= CLK_HZ;
                default: rdata <= 32'd0;
                endcase
            end
        end
    end
endmodule
