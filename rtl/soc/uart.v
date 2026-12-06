// UART 8N1 with a 64-byte TX FIFO and a 64-byte RX FIFO.
// 0x00 DATA: write = send byte; read = received byte, bit 31 set when the RX FIFO is empty
// 0x04 STATUS: [8:0] RX count, [16:10] TX free, [24] RX overrun (W1C)
// 0x08 DIV: clocks per bit (reset 469: 115 139 baud at 54 MHz)
module uart #(parameter [15:0] DIV_RESET = 16'd469) (
    input  wire        clk,
    input  wire        rst,
    input  wire        valid,
    input  wire [7:0]  addr,
    input  wire [31:0] wdata,
    input  wire [3:0]  wstrb,
    output reg         ready,
    output reg  [31:0] rdata,
    output reg         tx,
    input  wire        rx,
    output wire        irq
);
    reg [15:0] div;
    // ---------------- FIFOs
    reg [7:0] tf [0:63];
    reg [6:0] tw, tr;
    (* ram_style = "distributed" *) reg [7:0] rf [0:63];     // 64-byte receive FIFO
    reg [6:0] rw, rr;
    reg       ovr;
    wire [6:0] tcount = tw - tr;
    wire [6:0] rcount = rw - rr;
    assign irq = rcount != 7'd0;

    // ---------------- transmitter
    reg [9:0]  tsh;
    reg [3:0]  tbits;
    reg [15:0] tcnt;
    // ---------------- receiver
    reg [2:0]  rxs;
    reg [7:0]  rsh;
    reg [3:0]  rbits;
    reg [15:0] rcnt;
    reg        rbusy;

    wire go = valid && !ready;
    always @(posedge clk) begin
        ready <= 1'b0;
        rxs <= {rxs[1:0], rx};
        if (rst) begin
            div <= DIV_RESET; tw <= 7'd0; tr <= 7'd0; rw <= 7'd0; rr <= 7'd0; ovr <= 1'b0;
            tx <= 1'b1; tbits <= 4'd0; rbusy <= 1'b0; rxs <= 3'b111;
        end else begin
            // TX
            if (tbits == 4'd0) begin
                if (tcount != 7'd0) begin
                    tsh <= {1'b1, tf[tr[5:0]], 1'b0}; tr <= tr + 7'd1; tbits <= 4'd10; tcnt <= div;
                end
            end else if (tcnt == 16'd1) begin
                tx <= tsh[0]; tsh <= {1'b1, tsh[9:1]}; tbits <= tbits - 4'd1; tcnt <= div;
            end else tcnt <= tcnt - 16'd1;
            // RX: start bit, then sample in the middle of each bit
            if (!rbusy) begin
                if (!rxs[2]) begin rbusy <= 1'b1; rcnt <= {1'b0, div[15:1]}; rbits <= 4'd0; end
            end else if (rcnt == 16'd0) begin
                rcnt <= div - 16'd1;
                rbits <= rbits + 4'd1;
                if (rbits == 4'd0) begin
                    if (rxs[2]) rbusy <= 1'b0;                     // false start
                end else if (rbits <= 4'd8) rsh <= {rxs[2], rsh[7:1]};
                else begin
                    rbusy <= 1'b0;
                    if (rcount == 7'd64) ovr <= 1'b1;
                    else begin rf[rw[5:0]] <= rsh; rw <= rw + 7'd1; end
                end
            end else rcnt <= rcnt - 16'd1;
            // bus
            if (go) begin
                ready <= 1'b1;
                case (addr[3:2])
                2'd0: if (|wstrb) begin
                          if (tcount != 7'd64) begin tf[tw[5:0]] <= wdata[7:0]; tw <= tw + 7'd1; end
                          rdata <= 32'd0;
                      end else if (rcount == 7'd0) rdata <= 32'h8000_0000;
                      else begin rdata <= {24'd0, rf[rr[5:0]]}; rr <= rr + 7'd1; end
                2'd1: begin rdata <= {7'd0, ovr, 1'b0, 7'd64 - tcount, 3'd0, rcount};
                            if (|wstrb && wdata[24]) ovr <= 1'b0; end
                2'd2: begin rdata <= {16'd0, div}; if (|wstrb) div <= wdata[15:0]; end
                default: rdata <= 32'd0;
                endcase
            end
        end
    end
endmodule
